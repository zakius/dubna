// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_PREFERENCE_FIREFOX_CONTENT_COLOR_SCHEME_H_
#define CHROME_BROWSER_EXTENSIONS_API_PREFERENCE_FIREFOX_CONTENT_COLOR_SCHEME_H_

#include <optional>

#include "third_party/blink/public/mojom/css/preferred_color_scheme.mojom-shared.h"

class PrefService;

namespace content {
class SecurityPrincipal;
}

namespace extensions {

// The pref of Firefox's browserSettings.overrideContentColorScheme: "auto",
// "dark" or "light" (firefox_stored_settings.h).
inline constexpr char kFirefoxContentColorScheme[] =
    "firefox_add_ons.browser_settings.overrideContentColorScheme";

// The prefers-color-scheme that an add-on gives web pages and add-ons' pages;
// none for the browser's own pages, and while no add-on sets one.
std::optional<blink::mojom::PreferredColorScheme> FirefoxContentColorScheme(
    const PrefService& prefs,
    const content::SecurityPrincipal& page);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_PREFERENCE_FIREFOX_CONTENT_COLOR_SCHEME_H_
