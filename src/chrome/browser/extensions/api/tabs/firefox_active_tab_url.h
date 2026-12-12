// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_ACTIVE_TAB_URL_H_
#define CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_ACTIVE_TAB_URL_H_

namespace content {
class WebContents;
}

namespace extensions {

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): a tab's url and title
// for an add-on with activeTab on it. Firefox's activeTab gives them on every
// page, the new tab page and about: pages too. Chromium gives them only for
// the origin the grant holds, and a grant holds none for a page that a host
// pattern can't name (chrome://newtab, about:blank, an opaque origin), so a
// popup opened there would get a tab without its url (zakius/oganesson#192).
// True when `extension` is a Firefox add-on, has activeTab's tab permission
// on `tab_id`, the tab `contents` shows the page that activeTab was granted
// on (extensions/browser/firefox_active_tab_document.h), and that page is
// such a page.
bool FirefoxActiveTabShowsUrl(const Extension& extension,
                              content::WebContents& contents,
                              int tab_id);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_ACTIVE_TAB_URL_H_
