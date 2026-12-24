// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_GROUP_TABS_H_
#define CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_GROUP_TABS_H_

#include <optional>
#include <string>
#include <vector>

#include "base/memory/raw_ref.h"
#include "components/tab_groups/tab_group_id.h"
#include "components/tabs/public/tab_interface.h"

class ExtensionFunction;
class TabListInterface;

namespace extensions {

class WindowController;

// Firefox add-ons (dubna's webextensions/README.md): Firefox's error for a
// tabs.group() that would move a tab between private and normal windows, before
// the first tab moves. Null when there is none.
std::optional<std::string> FirefoxGroupPrivacyError(
    WindowController& target,
    const std::vector<WindowController*>& tab_windows);

// Where Firefox's tabs.group() puts the tabs. They stand in the order of the
// call. A new group starts at the first of them that is in its window, and
// comes right before or after the group that this tab leaves. Tabs that join a
// group stay on their side of it. Chromium keeps the tabs in the order of the
// tab strip, and puts a new group after the one its first tab leaves.
class FirefoxGroupedTabs {
 public:
  // Before the tabs move to `tab_list`'s window. `group` is empty for a new
  // one.
  FirefoxGroupedTabs(ExtensionFunction& function,
                     const std::vector<int>& tab_ids,
                     TabListInterface& tab_list,
                     const tab_groups::TabGroupId& group);
  FirefoxGroupedTabs(const FirefoxGroupedTabs&) = delete;
  FirefoxGroupedTabs& operator=(const FirefoxGroupedTabs&) = delete;
  ~FirefoxGroupedTabs();

  // Chromium has put the tabs into `group`.
  void Arrange(const tab_groups::TabGroupId& group);

 private:
  void Order(const std::vector<tabs::TabHandle>& tabs);

  const raw_ref<TabListInterface> tab_list_;
  // The first index of a new group, if one of its tabs is in the window.
  std::optional<int> start_;
  // The tabs from before the group and the others, in the order of the call. A
  // split view counts once, as its left tab.
  std::vector<tabs::TabHandle> from_left_;
  std::vector<tabs::TabHandle> from_right_;
};

// Whether Arrange() moves a group now. In Firefox a new group is made where it
// stays, so add-ons get no tabGroups.onMoved for it.
bool IsArrangingFirefoxGroup();

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_GROUP_TABS_H_
