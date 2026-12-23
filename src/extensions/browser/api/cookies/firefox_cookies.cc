// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/api/cookies/firefox_cookies.h"

#include <string_view>
#include <utility>

#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "extensions/browser/api/cookies/cookies_helpers.h"
#include "extensions/common/constants.h"
#include "extensions/common/extension.h"
#include "extensions/common/permissions/permission_set.h"
#include "extensions/common/permissions/permissions_data.h"
#include "extensions/common/url_pattern.h"
#include "extensions/common/url_pattern_set.h"
#include "mojo/public/cpp/bindings/callback_helpers.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "net/base/schemeful_site.h"
#include "net/cookies/cookie_util.h"
#include "net/cookies/site_for_cookies.h"
#include "services/network/public/mojom/cookie_manager.mojom.h"
#include "url/url_constants.h"

namespace extensions::firefox_cookies {

namespace {

constexpr char kPartitionKeyKey[] = "partitionKey";
constexpr char kTopLevelSiteKey[] = "topLevelSite";
// The site of about: pages: Firefox's name for it (ABOUT_URI_FIRST_PARTY_DOMAIN
// in OriginAttributes.cpp), and the same under a scheme that Chromium's
// partitions take. No page has it, as there is no .mozilla domain.
constexpr char kFirefoxAboutSite[] =
    "about://about.ef2a7dd5-93bc-417f-a698-142c3116864f.mozilla";
constexpr char kAboutSite[] =
    "https://ef2a7dd5-93bc-417f-a698-142c3116864f.mozilla";
// Firefox's message.
constexpr char kPartitionKeyError[] =
    "Invalid value for 'partitionKey' attribute";

// Whether the add-on's host permissions, with the user's and the policy's
// blocked hosts, let it at `host`'s pages over https: or http:.
bool MayAccessHost(const Extension& extension,
                   std::string_view host,
                   bool is_https) {
  return extension.permissions_data()->GetPageAccess(
             net::cookie_util::CookieOriginToURL(host, is_https),
             extension_misc::kUnknownTabId, /*error=*/nullptr) ==
         PermissionsData::PageAccess::kAllowed;
}

const net::CanonicalCookie* FindCookie(
    const Extension& extension,
    const net::CookieAccessResultList& cookies,
    const std::string& name,
    const std::optional<api::cookies::CookiePartitionKey>& partition_key) {
  for (const net::CookieWithAccessResult& found : cookies) {
    if (found.cookie.Name() == name &&
        cookies_helpers::
            CanonicalCookiePartitionKeyMatchesApiCookiePartitionKey(
                partition_key, found.cookie.PartitionKey()) &&
        MayAccess(extension, found.cookie)) {
      return &found.cookie;
    }
  }
  return nullptr;
}

void OnRemoved(mojo::Remote<network::mojom::CookieManager> manager,
               base::DictValue removed,
               base::OnceCallback<void(base::Value)> respond,
               bool success) {
  // Without `success` the cookie changed after it was found, so the one found
  // is gone too.
  std::move(respond).Run(base::Value(std::move(removed)));
}

void RemoveFound(mojo::Remote<network::mojom::CookieManager> manager,
                 scoped_refptr<const Extension> extension,
                 api::cookies::CookieDetails details,
                 base::OnceCallback<void(base::Value)> respond,
                 const net::CookieAccessResultList& cookies,
                 const net::CookieAccessResultList& excluded_cookies) {
  const net::CanonicalCookie* cookie =
      FindCookie(*extension, cookies, details.name, details.partition_key);
  if (!cookie) {
    std::move(respond).Run(base::Value());
    return;
  }
  api::cookies::Remove::Results::Details removed;
  // The URL as the add-on gave it: an add-on may compare the two.
  removed.url = details.url;
  removed.name = details.name;
  removed.store_id = *details.store_id;
  removed.first_party_domain = std::string();
  removed.partition_key =
      cookies_helpers::CreateCookie(*cookie, removed.store_id).partition_key;
  base::DictValue value = removed.ToValue();
  WriteFirefoxPartitionKey(value);

  network::mojom::CookieManager* raw_manager = manager.get();
  raw_manager->DeleteCanonicalCookie(
      *cookie, mojo::WrapCallbackWithDefaultInvokeIfNotRun(
                   base::BindOnce(&OnRemoved, std::move(manager),
                                  std::move(value), std::move(respond)),
                   /*success=*/false));
}

}  // namespace

bool MayAccess(const Extension& extension, const net::CanonicalCookie& cookie) {
  auto may_access_at = [&extension, &cookie](std::string_view host) {
    return MayAccessHost(extension, host, /*is_https=*/true) ||
           (!cookie.SecureAttribute() &&
            MayAccessHost(extension, host, /*is_https=*/false));
  };
  if (may_access_at(cookie.Domain())) {
    return true;
  }
  if (!cookie.IsDomainCookie()) {
    return false;
  }
  // The pages of a domain cookie's subdomains get it too: Domain() starts with
  // a dot, so each host with that ending is one.
  for (const URLPattern& pattern :
       extension.permissions_data()->active_permissions().explicit_hosts()) {
    if (pattern.host().ends_with(cookie.Domain()) &&
        may_access_at(pattern.host())) {
      return true;
    }
  }
  return false;
}

bool ParsePartitionKey(
    const GURL& url,
    std::optional<api::cookies::CookiePartitionKey>& partition_key,
    std::string& error) {
  if (!partition_key) {
    return true;
  }
  if (!partition_key->top_level_site) {
    if (partition_key->has_cross_site_ancestor) {
      error = kPartitionKeyError;
      return false;
    }
    return true;
  }
  // As in Firefox, "" and an add-on's own pages stand for no partition.
  GURL top_level_url(*partition_key->top_level_site);
  if (partition_key->top_level_site->empty() ||
      top_level_url.SchemeIs(kExtensionScheme) ||
      top_level_url.SchemeIs("moz-extension")) {
    partition_key.reset();
    return true;
  }
  if (top_level_url.SchemeIs(url::kAboutScheme)) {
    top_level_url = GURL(kAboutSite);
  }
  if (!top_level_url.is_valid() || !top_level_url.SchemeIsHTTPOrHTTPS()) {
    error = kPartitionKeyError;
    return false;
  }
  if (!url.is_empty()) {
    bool cross_site =
        !net::SiteForCookies::FromUrl(url).IsFirstParty(top_level_url);
    // Under another site, a page always has a cross-site ancestor.
    if (cross_site && partition_key->has_cross_site_ancestor == false) {
      error = kPartitionKeyError;
      return false;
    }
    partition_key->has_cross_site_ancestor =
        partition_key->has_cross_site_ancestor.value_or(cross_site);
  }
  partition_key->top_level_site = net::SchemefulSite(top_level_url).Serialize();
  return true;
}

base::Value FindCookieValue(
    const Extension& extension,
    const net::CookieAccessResultList& cookies,
    const std::string& name,
    const std::optional<api::cookies::CookiePartitionKey>& partition_key,
    const std::string& store_id) {
  const net::CanonicalCookie* cookie =
      FindCookie(extension, cookies, name, partition_key);
  if (!cookie) {
    return base::Value();
  }
  base::DictValue value =
      cookies_helpers::CreateCookie(*cookie, store_id).ToValue();
  WriteFirefoxPartitionKey(value);
  return base::Value(std::move(value));
}

base::ListValue GetAllResults(
    const std::vector<api::cookies::Cookie>& cookies) {
  base::ListValue values;
  for (const api::cookies::Cookie& cookie : cookies) {
    base::DictValue value = cookie.ToValue();
    WriteFirefoxPartitionKey(value);
    values.Append(std::move(value));
  }
  base::ListValue results;
  results.Append(std::move(values));
  return results;
}

void RemoveFoundCookie(scoped_refptr<const Extension> extension,
                       network::mojom::CookieManager& manager,
                       const GURL& url,
                       const net::CookiePartitionKeyCollection& partition_keys,
                       api::cookies::CookieDetails details,
                       base::OnceCallback<void(base::Value)> respond) {
  // `manager` may go before the cookies come, when the network service
  // restarts. The callbacks own a connection of their own.
  mojo::Remote<network::mojom::CookieManager> remote;
  manager.CloneInterface(remote.BindNewPipeAndPassReceiver());
  network::mojom::CookieManager* raw_remote = remote.get();
  cookies_helpers::GetCookieListFromManager(
      raw_remote, url, partition_keys,
      base::BindOnce(&RemoveFound, std::move(remote), std::move(extension),
                     std::move(details), std::move(respond)));
}

GURL SourceUrl(const GURL& url) {
  GURL::Replacements https;
  https.SetSchemeStr(url::kHttpsScheme);
  return url.ReplaceComponents(https);
}

void TakeDottedHost(GURL& url, std::optional<std::string>& domain) {
  std::string host(url.host());
  if (host.size() < 2 || !host.starts_with('.')) {
    return;
  }
  host.erase(0, 1);
  GURL::Replacements without_dot;
  without_dot.SetHostStr(host);
  url = url.ReplaceComponents(without_dot);
  if (!domain || domain->empty()) {
    domain = std::move(host);
  }
}

std::unique_ptr<net::CanonicalCookie> Partitioned(
    const net::CanonicalCookie& cookie,
    const net::CookiePartitionKey& partition_key) {
  return net::CanonicalCookie::FromStorage(
      cookie.Name(), cookie.Value(), cookie.Domain(), cookie.Path(),
      cookie.CreationDate(), cookie.ExpiryDate(), cookie.LastAccessDate(),
      cookie.LastUpdateDate(), cookie.SecureAttribute(), cookie.IsHttpOnly(),
      cookie.SameSite(), cookie.Priority(), partition_key,
      cookie.SourceScheme(), cookie.SourcePort(), cookie.SourceType(),
      net::CanonicalCookieFromStorageCallSite::kCookieManager);
}

void WriteFirefoxPartitionKey(base::DictValue& dict) {
  base::DictValue* partition_key = dict.FindDict(kPartitionKeyKey);
  if (!partition_key) {
    dict.Set(kPartitionKeyKey, base::Value());
    return;
  }
  if (*partition_key->FindString(kTopLevelSiteKey) == kAboutSite) {
    partition_key->Set(kTopLevelSiteKey, kFirefoxAboutSite);
  }
}

}  // namespace extensions::firefox_cookies
