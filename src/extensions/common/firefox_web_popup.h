// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_COMMON_FIREFOX_WEB_POPUP_H_
#define EXTENSIONS_COMMON_FIREFOX_WEB_POPUP_H_

#include <string>

class GURL;

namespace extensions {

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): whether `url` is a web
// page that `extension` may have as its action's popup, from setPopup() or the
// manifest's default_popup. As in Firefox, a Manifest V2 add-on may on the
// desktop; one of Manifest V3 may not, nor any on Android. Chromium takes only
// the extension's own pages.
//
// The page loads as in a tab: in its site's process, without the add-on's
// APIs. What the popup's host does for it is in
// extensions/browser/firefox_web_page_host.h.
bool IsFirefoxWebPopup(const Extension& extension, const GURL& url);

// Whether `url` is a web page that `extension` may have in its sidebar, from
// setPanel() or a navigation of the sidebar's page. As in Firefox, an add-on of
// either manifest version may.
bool IsFirefoxWebSidebar(const Extension& extension, const GURL& url);

// The address returned by getPopup() or getPanel().
std::string FirefoxActionURL(const Extension& extension, const GURL& url);

}  // namespace extensions

#endif  // EXTENSIONS_COMMON_FIREFOX_WEB_POPUP_H_
