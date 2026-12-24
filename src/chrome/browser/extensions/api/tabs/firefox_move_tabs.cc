// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/tabs/firefox_move_tabs.h"

#include <algorithm>
#include <map>

#include "chrome/browser/extensions/api/tabs/tabs_util.h"
#include "chrome/browser/extensions/chrome_extension_function_details.h"
#include "chrome/browser/extensions/extension_tab_util.h"
#include "chrome/browser/extensions/window_controller.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/tab_list/tab_list_interface.h"
#include "components/tabs/public/tab_interface.h"
#include "extensions/browser/extension_function.h"

namespace extensions {

namespace {

TabListInterface* GetTabList(WindowController* window) {
  BrowserWindowInterface* const browser =
      window ? window->GetBrowserWindowInterface() : nullptr;
  return browser ? TabListInterface::From(browser) : nullptr;
}

int PinnedTabCount(TabListInterface& tab_list) {
  int count = 0;
  while (count < tab_list.GetTabCount() && tab_list.GetTab(count)->IsPinned()) {
    ++count;
  }
  return count;
}

}  // namespace

// Follows move() in Firefox's browser/components/extensions/parent/ext-tabs.js.
bool MoveTabsAsFirefox(ExtensionFunction& function,
                       const std::vector<int>& tab_ids,
                       std::optional<int> window_id,
                       int index,
                       FirefoxMoveTab move_tab,
                       std::string* error) {
  WindowController* destination = nullptr;
  if (window_id) {
    destination = ExtensionTabUtil::GetControllerFromWindowID(
        ChromeExtensionFunctionDetails(&function), *window_id, error);
    if (!destination) {
      return false;
    }
  }

  const auto get_tab = [&](int tab_id, WindowController** window,
                           int* tab_index) {
    content::WebContents* contents = nullptr;
    return tabs_util::GetTabById(tab_id, function.browser_context(),
                                 function.include_incognito_information(),
                                 window, &contents, tab_index, error);
  };
  for (int tab_id : tab_ids) {
    WindowController* window = nullptr;
    int tab_index = -1;
    if (!get_tab(tab_id, &window, &tab_index)) {
      return false;
    }
  }

  // Where the last tab went, by window ID.
  std::map<int, int> last_index;
  for (int tab_id : tab_ids) {
    WindowController* source = nullptr;
    int tab_index = -1;
    if (!get_tab(tab_id, &source, &tab_index)) {
      return false;
    }
    WindowController* const target = destination ? destination : source;
    TabListInterface* const source_list = GetTabList(source);
    TabListInterface* const tab_list = GetTabList(target);
    if (!source_list || !tab_list) {
      // `move_tab` has the error for a window without a tab strip.
      if (!move_tab(tab_id, index)) {
        return false;
      }
      continue;
    }

    const int target_id = target->GetWindowId();
    const bool same_window = source->GetWindowId() == target_id;
    if (same_window && tab_list->GetTabCount() == 1) {
      last_index[target_id] = 0;
      continue;
    }
    if (source->profile()->IsOffTheRecord() !=
        target->profile()->IsOffTheRecord()) {
      continue;
    }

    int new_index;
    const auto last = last_index.find(target_id);
    if (last == last_index.end()) {
      const int max_index = tab_list->GetTabCount() - (same_window ? 1 : 0);
      new_index = index < 0 ? max_index : std::min(index, max_index);
    } else if (same_window && tab_index <= last->second) {
      // The last tab moves one to the left as this one leaves its place.
      new_index = last->second;
    } else {
      new_index = last->second + 1;
    }

    const int pinned_tabs = PinnedTabCount(*tab_list);
    const bool pinned = source_list->GetTab(tab_index)->IsPinned();
    if (pinned ? new_index > pinned_tabs : new_index < pinned_tabs) {
      continue;
    }

    const std::optional<int> moved_to = move_tab(tab_id, new_index);
    if (!moved_to) {
      return false;
    }
    last_index[target_id] = *moved_to;
  }
  return true;
}

}  // namespace extensions
