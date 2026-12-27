// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_FIREFOX_VIEW_ZOOM_H_
#define CHROME_BROWSER_EXTENSIONS_FIREFOX_VIEW_ZOOM_H_

#include <optional>

namespace content {
class RenderFrameHost;
class WebContents;
}  // namespace content

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): Ctrl and the mouse wheel
// zoom an add-on's popup or sidebar, as in Firefox
// (ExtensionViewHost::ContentsZoomChange()). The zoom is that view's alone and
// ends with it. Chromium zooms neither.

// The zoom level that the page of the view `contents` has for itself, if it has
// one.
std::optional<double> FirefoxViewZoomLevel(content::WebContents& contents);

// Gives the view's next page, in `frame`, that level too.
void SetFirefoxViewZoomLevel(content::WebContents& contents,
                             content::RenderFrameHost& frame,
                             double zoom_level);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_FIREFOX_VIEW_ZOOM_H_
