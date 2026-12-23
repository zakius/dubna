// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include <set>
#include <string>
#include <utility>
#include <vector>

#include "base/barrier_callback.h"
#include "base/base64.h"
#include "base/functional/bind.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/values.h"
#include "chrome/browser/extensions/api/top_sites/top_sites_api.h"
#include "chrome/browser/favicon/favicon_service_factory.h"
#include "chrome/browser/history/history_service_factory.h"
#include "chrome/browser/history/top_sites_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/common/extensions/api/top_sites.h"
#include "components/favicon/core/favicon_service.h"
#include "components/favicon_base/favicon_types.h"
#include "components/history/core/browser/history_service.h"
#include "components/history/core/browser/top_sites.h"
#include "components/keyed_service/core/service_access_type.h"
#include "url/gurl.h"

// Firefox add-ons (dubna's webextensions/README.md): topSites.get() with
// Firefox's options. Chromium's takes none and gives the 10 sites of its new
// tab page; Firefox's reads up to 100 from the history.
namespace extensions {

namespace {

constexpr int kDefaultLimit = 12;

// What the history is asked for: enough for 100 sites once the blocked ones
// and a domain's other pages are left out.
constexpr int kMostVisited = 1000;

// A site's place in the list and its icon as a data: URL, empty without one.
using Favicon = std::pair<size_t, std::string>;

Favicon ToFavicon(size_t index,
                  const favicon_base::FaviconRawBitmapResult& result) {
  if (!result.is_valid()) {
    return {index, std::string()};
  }
  return {index, base::StrCat({"data:image/png;base64,",
                               base::Base64Encode(*result.bitmap_data)})};
}

std::string WithoutWww(const GURL& url) {
  std::string host(url.host());
  return base::StartsWith(host, "www.") ? host.substr(4) : host;
}

}  // namespace

ExtensionFunction::ResponseAction TopSitesGetFunction::RunForFirefox() {
  std::optional<api::top_sites::Get::Params> params =
      api::top_sites::Get::Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);
  FirefoxOptions options =
      params->options ? std::move(*params->options) : FirefoxOptions();

  Profile* profile = Profile::FromBrowserContext(browser_context());
  if (options.newtab.value_or(false)) {
    // The new tab page's own list, which leaves nothing to choose.
    options.one_per_domain = false;
    options.include_blocked = true;
    scoped_refptr<history::TopSites> top_sites =
        TopSitesFactory::GetForProfile(profile);
    if (!top_sites) {
      return RespondNow(Error(kUnknownErrorDoNotUse));
    }
    top_sites->GetMostVisitedURLs(base::BindOnce(
        &TopSitesGetFunction::OnFirefoxSites, this, std::move(options)));
    return did_respond() ? AlreadyResponded() : RespondLater();
  }

  history::HistoryService* history = HistoryServiceFactory::GetForProfile(
      profile, ServiceAccessType::EXPLICIT_ACCESS);
  if (!history) {
    return RespondNow(Error(kUnknownErrorDoNotUse));
  }
  history->QueryMostVisitedURLs(
      kMostVisited,
      base::BindOnce(
          [](base::OnceCallback<void(const history::MostVisitedURLList&)>
                 callback,
             history::MostVisitedURLList sites) {
            std::move(callback).Run(sites);
          },
          base::BindOnce(&TopSitesGetFunction::OnFirefoxSites, this,
                         std::move(options))),
      &firefox_tracker_);
  return RespondLater();
}

void TopSitesGetFunction::OnFirefoxSites(
    FirefoxOptions options,
    const history::MostVisitedURLList& data) {
  Profile* profile = Profile::FromBrowserContext(browser_context());
  scoped_refptr<history::TopSites> top_sites =
      TopSitesFactory::GetForProfile(profile);
  const bool one_per_domain = options.one_per_domain.value_or(true);
  const bool include_blocked = options.include_blocked.value_or(false);
  const size_t limit = options.limit.value_or(kDefaultLimit);

  std::vector<GURL> urls;
  base::ListValue sites;
  std::set<std::string> domains;
  for (const history::MostVisitedURL& site : data) {
    if (sites.size() == limit) {
      break;
    }
    if (!site.url.SchemeIsHTTPOrHTTPS() ||
        (!include_blocked && top_sites && top_sites->IsBlocked(site.url)) ||
        (one_per_domain && !domains.insert(WithoutWww(site.url)).second)) {
      continue;
    }
    urls.push_back(site.url);
    sites.Append(base::DictValue()
                     .Set("type", "url")
                     .Set("url", site.url.spec())
                     .Set("title", site.title)
                     .Set("favicon", base::Value()));
  }

  favicon::FaviconService* favicons = FaviconServiceFactory::GetForProfile(
      profile, ServiceAccessType::EXPLICIT_ACCESS);
  if (!options.include_favicon.value_or(false) || !favicons) {
    Respond(WithArguments(std::move(sites)));
    return;
  }

  auto add_favicon = base::BarrierCallback<Favicon>(
      urls.size(), base::BindOnce(&TopSitesGetFunction::OnFirefoxFavicons, this,
                                  std::move(sites)));
  for (size_t i = 0; i < urls.size(); ++i) {
    favicons->GetRawFaviconForPageURL(
        urls[i], {favicon_base::IconType::kFavicon},
        /*desired_size_in_pixel=*/0, /*fallback_to_host=*/true,
        base::BindOnce(&ToFavicon, i).Then(add_favicon), &firefox_tracker_);
  }
}

void TopSitesGetFunction::OnFirefoxFavicons(base::ListValue sites,
                                            std::vector<Favicon> favicons) {
  for (Favicon& favicon : favicons) {
    if (!favicon.second.empty()) {
      sites[favicon.first].GetDict().Set("favicon", std::move(favicon.second));
    }
  }
  Respond(WithArguments(std::move(sites)));
}

}  // namespace extensions
