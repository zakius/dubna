// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_FIREFOX_BROWSER_STYLE_H_
#define EXTENSIONS_RENDERER_FIREFOX_BROWSER_STYLE_H_

class GURL;

namespace blink {
class WebLocalFrame;
}

namespace extensions {

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): "browser_style": true in
// a Firefox add-on's Manifest V2 browser_action, page_action, options_ui or
// sidebar_action gives its popup, options page or sidebar page Firefox's
// extension.css (resources/firefox_extension.css), which Firefox adds to such
// a page as an author sheet after the page's own, all its rules in one
// @layer: the page's rules outside a layer win over it, its layer wins over
// the page's layers (web_firefox_browser_style.h). browser_style defaults to
// false in the actions and to true in options_ui and sidebar_action, and
// Firefox ignores it for an options page that opens in a tab and in Manifest
// V3. The sheet's html and body have no margin: a popup's body of 200 by 200
// pixels makes a popup of that size, where the default 8-pixel margin made it
// 216 here. The sheet also gives the browser-style classes Firefox's look.
// Other extensions' pages stay as Chromium shows them.

// Adds the sheet to `frame`, a new document at `document_url` of
// `extension`, if it is a page with browser_style: the top document of the
// add-on's popup or sidebar, or its options_ui page. The add-on's page_action
// has the popup when the document is its default_popup; otherwise the
// browser_action has it.
void InsertFirefoxBrowserStyle(blink::WebLocalFrame* frame,
                               const Extension* extension,
                               const GURL& document_url);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_FIREFOX_BROWSER_STYLE_H_
