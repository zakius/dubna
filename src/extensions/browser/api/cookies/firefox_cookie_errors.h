// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_API_COOKIES_FIREFOX_COOKIE_ERRORS_H_
#define EXTENSIONS_BROWSER_API_COOKIES_FIREFOX_COOKIE_ERRORS_H_

#include <string>

#include "base/values.h"
#include "extensions/common/api/cookies.h"
#include "net/cookies/cookie_inclusion_status.h"
#include "url/gurl.h"

// Firefox add-ons (dubna's webextensions/README.md): cookies.set()'s errors as
// Firefox gives them, for a Firefox add-on (IsFirefoxAddOn()). Firefox's
// ext-cookies.js checks the add-on's permission for the URL and the cookie's
// domain first, then its cookie service checks the cookie
// (netwerk/cookie/CookieValidation.cpp), each with its own text.
namespace extensions::firefox_cookie_errors {

// Firefox's error when the add-on may not set a cookie at the URL: the URL
// isn't http: or https:, the add-on has no host permission for it, or the
// cookie's domain isn't one the URL may set. `details` is set()'s argument
// as the add-on gave it, which Firefox's error repeats as JSON.
std::string PermissionDenied(const base::Value& details);

// Firefox's error for a cookie without a domain at `url` when it refuses the
// URL's host as the cookie's, as one with an empty label ("example..com"),
// which Chromium takes. Empty when it takes the host.
std::string InvalidHost(const api::cookies::Set::Params::Details& details,
                        const GURL& url);

// Firefox's error for the cookie of set()'s `details` at `url` that Chromium
// refused for the reasons in `status`. `given` is the argument as the add-on
// gave it. The first of Firefox's checks that the cookie fails picks the
// text, as in Firefox; a reason Firefox has no text for keeps Chromium's.
std::string Rejected(const api::cookies::Set::Params::Details& details,
                     const base::Value& given,
                     const GURL& url,
                     const net::CookieInclusionStatus& status);

}  // namespace extensions::firefox_cookie_errors

#endif  // EXTENSIONS_BROWSER_API_COOKIES_FIREFOX_COOKIE_ERRORS_H_
