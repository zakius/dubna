// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_TAB_ATTENTION_H_
#define CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_TAB_ATTENTION_H_

namespace tabs {
class TabInterface;
}  // namespace tabs

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): Firefox's tab.attention,
// whether a tab in the background asks for the user, such as with an alert()
// that waits until the tab is shown. The tab strip marks such a tab. As in
// Firefox, the active tab of a window never does: Chromium also marks that one
// while its window is behind another.
bool FirefoxTabNeedsAttention(const tabs::TabInterface& tab);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_TAB_ATTENTION_H_
