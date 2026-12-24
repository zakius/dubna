// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_PREVIOUS_TAB_H_
#define CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_PREVIOUS_TAB_H_

#include <map>
#include <optional>

#include "components/tabs/public/tab_interface.h"

class TabListInterface;

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): the previousTabId of
// Firefox's tabs.onActivated. Chromium's TabListInterfaceObserver names only
// the tab that became active, so the router keeps each window's active tab
// here.
class FirefoxPreviousTab {
 public:
  FirefoxPreviousTab();
  FirefoxPreviousTab(const FirefoxPreviousTab&) = delete;
  FirefoxPreviousTab& operator=(const FirefoxPreviousTab&) = delete;
  ~FirefoxPreviousTab();

  // `tab` is now the active tab of `tab_list`. Returns the ID of the one before
  // it, or nullopt when that tab closed or moved to another window.
  std::optional<int> Activated(TabListInterface& tab_list,
                               tabs::TabInterface& tab);

  // Whether `tab` was the active tab of the window when Activated() last ran
  // for it.
  bool IsActive(int window_id, const tabs::TabInterface& tab) const;

 private:
  // By window ID.
  std::map<int, tabs::TabHandle> active_tabs_;
};

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_PREVIOUS_TAB_H_
