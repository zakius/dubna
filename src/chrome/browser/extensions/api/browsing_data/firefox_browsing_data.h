// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_BROWSING_DATA_FIREFOX_BROWSING_DATA_H_
#define CHROME_BROWSER_EXTENSIONS_API_BROWSING_DATA_FIREFOX_BROWSING_DATA_H_

#include <optional>

#include "base/values.h"

namespace extensions {

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): Firefox's
// RemovalOptions.hostnames as Chromium's `origins`, each host's https: and
// http: origin, for a Firefox add-on that sets it. Chromium clears cookies
// for an origin's whole registrable domain, and so does Firefox for a
// hostname's subdomains: Facebook Container clears facebook.com this way.
std::optional<base::ListValue> FirefoxHostnamesAsOrigins(
    const Extension* extension,
    const base::DictValue& options);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_BROWSING_DATA_FIREFOX_BROWSING_DATA_H_
