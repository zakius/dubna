// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_API_COOKIES_FIREFOX_COOKIES_H_
#define EXTENSIONS_BROWSER_API_COOKIES_FIREFOX_COOKIES_H_

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/functional/callback_forward.h"
#include "base/memory/scoped_refptr.h"
#include "base/values.h"
#include "extensions/common/api/cookies.h"
#include "net/cookies/canonical_cookie.h"
#include "net/cookies/cookie_partition_key.h"
#include "net/cookies/cookie_partition_key_collection.h"
#include "services/network/public/mojom/cookie_manager.mojom-forward.h"
#include "url/gurl.h"

namespace extensions {
class Extension;
}

// Firefox add-ons (dubna's webextensions/README.md): which cookies the cookies
// API gives a Firefox add-on (IsFirefoxAddOn()), and in what shape, as in
// Firefox's ext-cookies.js. Firefox holds each cookie against the add-on's
// host permissions, where Chromium holds the call's URL against them.
namespace extensions::firefox_cookies {

// Whether the add-on reads, removes and hears of `cookie`, as Firefox's
// MatchPatternCore::MatchesCookie(): when its host permissions cover a page
// that gets the cookie. So an https: permission gives the host's cookies,
// Secure or not, an http: one only those that aren't Secure, and a
// subdomain's permission gives the parent domain's cookies too.
bool MayAccess(const Extension& extension, const net::CanonicalCookie& cookie);

// Checks a call's partitionKey as Firefox does, and writes it as Chromium's
// cookies_helpers match it: the topLevelSite as a site, and
// hasCrossSiteAncestor worked out from `url`, the call's, unless that is empty
// (getAll()). An about: page is a top-level site to Firefox; Chromium has no
// partition for it, so a site that no page can have stands for it. False, with
// Firefox's `error`, when Firefox refuses it.
bool ParsePartitionKey(
    const GURL& url,
    std::optional<api::cookies::CookiePartitionKey>& partition_key,
    std::string& error);

// What cookies.get() gives, and cookies.set() after it: the first of
// `cookies`, a URL's, with the name and partition key that the add-on may
// access, or null.
base::Value FindCookieValue(
    const Extension& extension,
    const net::CookieAccessResultList& cookies,
    const std::string& name,
    const std::optional<api::cookies::CookiePartitionKey>& partition_key,
    const std::string& store_id);

// cookies.getAll()'s results.
base::ListValue GetAllResults(const std::vector<api::cookies::Cookie>& cookies);

// cookies.remove(): removes the cookie that get() gives for the same `details`,
// that one alone, and passes Firefox's details of it, or null, to `respond`.
// `details` names its store, whose cookie manager is `manager`.
void RemoveFoundCookie(scoped_refptr<const Extension> extension,
                       network::mojom::CookieManager& manager,
                       const GURL& url,
                       const net::CookiePartitionKeyCollection& partition_keys,
                       api::cookies::CookieDetails details,
                       base::OnceCallback<void(base::Value)> respond);

// The URL that sets an add-on's cookie in place of `url`: the same over
// https:. From http:, Chromium sets no Secure cookie and replaces none, as for
// a page; Firefox's cookies.set() does both. The caller has checked the
// add-on's permission for `url`.
GURL SourceUrl(const GURL& url);

// Firefox makes cookies.set() with the URL "http://.example.com/" and no domain
// a cookie of the whole domain, as with the domain "example.com"; Chromium
// refuses such a host. Takes the host's leading dot from `url` and gives
// `domain` the host, unless it has one.
void TakeDottedHost(GURL& url, std::optional<std::string>& domain);

// `cookie`, unpartitioned and without Secure, in the partition `partition_key`.
// Firefox takes such a cookie from an add-on, and not from a page. Chromium's
// checks, which cookies.set() runs on it before, take neither. The cookie store
// keeps it by its source type (canonical_cookie.cc).
std::unique_ptr<net::CanonicalCookie> Partitioned(
    const net::CanonicalCookie& cookie,
    const net::CookiePartitionKey& partition_key);

// Gives the partitionKey of `dict`, a cookie's or remove()'s details, Firefox's
// form: null if it has none, and Firefox's name for the site of about: pages.
void WriteFirefoxPartitionKey(base::DictValue& dict);

}  // namespace extensions::firefox_cookies

#endif  // EXTENSIONS_BROWSER_API_COOKIES_FIREFOX_COOKIES_H_
