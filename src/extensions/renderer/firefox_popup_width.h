// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_FIREFOX_POPUP_WIDTH_H_
#define EXTENSIONS_RENDERER_FIREFOX_POPUP_WIDTH_H_

namespace blink {
class WebLocalFrame;
}

namespace extensions {

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): a Firefox add-on's popup
// is as wide as Firefox makes it when it sizes the popup to its content: as
// wide as the content up to 800 pixels, so a popup of wrapping text is 800
// pixels wide, where Chromium's wraps the text at its longest word. Blink
// sizes it (third_party/blink/renderer/core/frame/firefox_popup_width.h).
// Other extensions' popups keep Chromium's sizing.

// Gives `frame`, a new document of `extension`, Firefox's popup width if it
// is the top document of a Firefox add-on's popup. `extension` is null for a
// web page, which such a popup can show too; the browser then tells its frame
// that it is a popup (extensions/browser/firefox_web_page_host.h).
void MaybeUseFirefoxPopupWidth(blink::WebLocalFrame* frame,
                               const Extension* extension);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_FIREFOX_POPUP_WIDTH_H_
