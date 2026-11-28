// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef THIRD_PARTY_BLINK_PUBLIC_WEB_WEB_FIREFOX_BROWSER_STYLE_H_
#define THIRD_PARTY_BLINK_PUBLIC_WEB_WEB_FIREFOX_BROWSER_STYLE_H_

namespace blink {

// Firefox add-ons (dubna's webextensions/README.md): the key with which
// extensions/renderer/firefox_browser_style.cc inserts Firefox's
// extension.css in a Firefox add-on's page (WebDocument::InsertStyleSheet()).
// Firefox adds that sheet after the page's own sheets, and all its rules are
// in one @layer: the page's rules outside a layer win over it, but its layer
// comes after the page's layers and wins over them. Blink puts the other
// inserted author sheets before the document's sheets, and this one after
// them, adopted sheets included (style_sheet_collection.cc).
inline constexpr char kWebFirefoxBrowserStyleSheetKey[] =
    "firefox-browser-style";

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_PUBLIC_WEB_WEB_FIREFOX_BROWSER_STYLE_H_
