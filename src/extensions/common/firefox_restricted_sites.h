// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_COMMON_FIREFOX_RESTRICTED_SITES_H_
#define EXTENSIONS_COMMON_FIREFOX_RESTRICTED_SITES_H_

#include <string_view>

#include "base/containers/span.h"

class GURL;

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): Mozilla's add-on, account
// and support sites, which Firefox keeps every add-on off, whatever hosts it
// may access: no content scripts, no webRequest and declarativeNetRequest, and
// no reading of answers. It is Firefox's default for the pref
// extensions.webextensions.restrictedDomains. An add-on that could change
// addons.mozilla.org could choose what the user installs from there.
//
// Only for Firefox add-ons: Chrome's extensions and the built-in uBlock Origin
// are kept off the Chrome Web Store alone, as in Chromium.
base::span<const std::string_view> FirefoxRestrictedHosts();

// Whether `url` is on one of them, with any scheme and port.
bool IsFirefoxRestrictedSite(const GURL& url);

}  // namespace extensions

#endif  // EXTENSIONS_COMMON_FIREFOX_RESTRICTED_SITES_H_
