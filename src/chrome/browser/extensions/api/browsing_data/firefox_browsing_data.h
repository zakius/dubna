// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_BROWSING_DATA_FIREFOX_BROWSING_DATA_H_
#define CHROME_BROWSER_EXTENSIONS_API_BROWSING_DATA_FIREFOX_BROWSING_DATA_H_

#include <optional>
#include <string>
#include <vector>

#include "base/functional/callback_forward.h"
#include "base/time/time.h"
#include "base/values.h"

class Profile;

namespace extensions {

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): Firefox's
// RemovalOptions.hostnames, for a Firefox add-on that sets it.
std::optional<std::vector<std::string>> FirefoxHostnames(
    const Extension* extension,
    const base::DictValue& options);

// Each hostname's https: and http: origin, as Chromium's `origins` takes
// them, for the data types other than cookies.
base::ListValue FirefoxHostnameOrigins(
    const std::vector<std::string>& hostnames);

// Firefox removes only the cookies whose domain, without its leading dot, is
// one of `hostnames`; Chromium's origin filter would clear the whole
// registrable domain, a tracker's subdomain taking the site's sign-in along.
// Runs `done` once they are gone.
void RemoveFirefoxHostCookies(Profile* profile,
                              const std::vector<std::string>& hostnames,
                              base::Time since,
                              base::OnceClosure done);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_BROWSING_DATA_FIREFOX_BROWSING_DATA_H_
