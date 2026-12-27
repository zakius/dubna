// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_ZOOM_H_
#define CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_ZOOM_H_

#include <optional>
#include <string>

namespace content {
class WebContents;
}

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): the zoom factor of
// `zoom_level`, with Firefox's two decimals. Chromium keeps the level, whose
// factor comes out as 2.0000000000000004 after setZoom(2).
double FirefoxZoomFactor(double zoom_level);

// The zoom factor of a tab, 1 for one that can't be zoomed.
double FirefoxTabZoomFactor(content::WebContents& contents);

// Why Firefox refuses tabs.setZoom(`zoom_factor`), if it does.
std::optional<std::string> FirefoxZoomError(double zoom_factor);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_ZOOM_H_
