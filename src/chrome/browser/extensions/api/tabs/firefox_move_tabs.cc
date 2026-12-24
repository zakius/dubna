// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/tabs/firefox_move_tabs.h"

#include <algorithm>
#include <map>
#include <memory>
#include <utility>

#include "chrome/browser/extensions/api/tabs/firefox_moved_tab_events.h"
#include "chrome/browser/extensions/api/tabs/tabs_util.h"
#include "chrome/browser/extensions/chrome_extension_function_details.h"
#include "chrome/browser/extensions/extension_tab_util.h"
#include "chrome/browser/extensions/window_controller.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/tab_list/tab_list_interface.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "components/split_tabs/split_tab_id.h"
#include "components/tab_groups/tab_group_id.h"
#include "components/tabs/public/tab_interface.h"
#include "extensions/browser/extension_function.h"

#if !BUILDFLAG(IS_ANDROID)
#include "chrome/browser/tab_group_sync/tab_group_sync_service_factory.h"
#include "chrome/browser/ui/tabs/tab_enums.h"
#include "chrome/browser/ui/tabs/tab_group_model.h"
#include "chrome/browser/ui/tabs/tab_model.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "components/saved_tab_groups/public/tab_group_sync_service.h"
#include "components/tabs/public/tab_group.h"
#include "ui/gfx/range/range.h"
#endif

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
std::optional<std::vector<int>> MoveTabsAsFirefox(
    ExtensionFunction& function,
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
      return std::nullopt;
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
      return std::nullopt;
    }
  }

  const ScopedFirefoxActivationHold activation_hold(function.browser_context());
  // Where the last tab went, by window ID.
  std::map<int, int> last_index;
  std::vector<int> moved;
  std::vector<int> to_move = tab_ids;
  while (!to_move.empty()) {
    const int tab_id = to_move.front();
    to_move.erase(to_move.begin());
    WindowController* source = nullptr;
    int tab_index = -1;
    if (!get_tab(tab_id, &source, &tab_index)) {
      return std::nullopt;
    }
    WindowController* const target = destination ? destination : source;
    TabListInterface* const source_list = GetTabList(source);
    TabListInterface* const tab_list = GetTabList(target);
    if (!source_list || !tab_list) {
      // `move_tab` has the error for a window without a tab strip.
      if (!move_tab(tab_id, index)) {
        return std::nullopt;
      }
      moved.push_back(tab_id);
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

    std::vector<int> together;
    for (::tabs::TabInterface* tab :
         FirefoxTabsTogether(*source_list, *source_list->GetTab(tab_index))) {
      together.push_back(ExtensionTabUtil::GetTabId(tab->GetContents()));
    }
#if !BUILDFLAG(IS_ANDROID)
    if (together.size() == 2) {
      if (!ExtensionTabUtil::IsTabStripEditable(*source->profile())) {
        *error = ExtensionTabUtil::kTabStripNotEditableError;
        return std::nullopt;
      }
      TabStripModel& tab_strip =
          *source->GetBrowserWindowInterface()->GetTabStripModel();
      ::tabs::TabInterface* const tab = tab_strip.GetTabAtIndex(tab_index);
      const bool is_left = together[0] == tab_id;
      const int other_id = together[is_left ? 1 : 0];
      const int other_index = tab_index + (is_left ? 1 : -1);
      bool swap = false;
      if (!to_move.empty() && to_move.front() == other_id) {
        swap = !is_left;
      } else if (std::ranges::contains(to_move, other_id)) {
        tab_strip.RemoveSplit(*tab->GetSplit());
        together = {tab_id};
      } else if (same_window) {
        swap = other_index == new_index;
      }
      if (swap) {
        const int right = std::max(tab_index, other_index);
        tab_strip.MoveWebContentsAt(right, right - 1,
                                    /*select_after_move=*/false,
                                    tab->GetGroup());
        std::ranges::reverse(together);
      }
    }
#endif

    const std::optional<int> moved_to = move_tab(tab_id, new_index);
    if (!moved_to) {
      return std::nullopt;
    }
    last_index[target_id] =
        together.back() == tab_id ? *moved_to : *moved_to + 1;
    for (int id : together) {
      // The other tab of a split view is in the answer if the call names it.
      // A tab that the call names twice is there twice, as in Firefox.
      const size_t named = std::erase(to_move, id) + (id == tab_id ? 1 : 0);
      moved.insert(moved.end(), named, id);
    }
  }
  return moved;
}

std::vector<::tabs::TabInterface*> FirefoxTabsTogether(
    TabListInterface& tab_list,
    ::tabs::TabInterface& tab) {
  const std::optional<split_tabs::SplitTabId> split = tab.GetSplit();
  if (!split) {
    return {&tab};
  }
  const int index = tab_list.GetIndexOfTab(tab.GetHandle());
  if (index > 0 && tab_list.GetTab(index - 1)->GetSplit() == split) {
    return {tab_list.GetTab(index - 1), &tab};
  }
  return {&tab, tab_list.GetTab(index + 1)};
}

void MoveFirefoxTab(TabListInterface& tab_list,
                    ::tabs::TabInterface& tab,
                    int index) {
#if BUILDFLAG(IS_ANDROID)
  tab_list.MoveTab(tab.GetHandle(), index);
#else
  TabStripModel& tab_strip =
      *tab.GetBrowserWindowInterface()->GetTabStripModel();
  const bool pinned = tab.IsPinned();
  const int pinned_tabs = tab_strip.IndexOfFirstNonPinnedTab();
  index =
      pinned ? std::min(index, pinned_tabs - 1) : std::max(index, pinned_tabs);
  if (tab_strip.GetIndexOfTab(&tab) == index) {
    return;
  }

  const std::vector<::tabs::TabInterface*> together =
      FirefoxTabsTogether(tab_list, tab);
  const int length = static_cast<int>(together.size());
  const int start = tab_strip.GetIndexOfTab(together[0]);
  const bool forwards = index > start;
  const int neighbor_index = forwards ? index + length - 1 : index;

  // Where the moved tabs go, counted before they leave their places.
  int insert_at = tab_strip.count();
  std::optional<tab_groups::TabGroupId> group;
  if (neighbor_index < tab_strip.count()) {
    const std::vector<::tabs::TabInterface*> neighbors =
        FirefoxTabsTogether(tab_list, *tab_strip.GetTabAtIndex(neighbor_index));
    if (neighbors == together) {
      return;
    }
    insert_at = tab_strip.GetIndexOfTab(neighbors[0]);
    if (forwards) {
      insert_at += static_cast<int>(neighbors.size());
    }
    group = neighbors[0]->GetGroup();
  }
  if (pinned) {
    insert_at = std::min(insert_at, pinned_tabs);
    group = std::nullopt;
  }
  const int new_start = insert_at > start ? insert_at - length : insert_at;
  if (new_start == start && group == tab.GetGroup()) {
    return;
  }

  if (const std::optional<split_tabs::SplitTabId> split = tab.GetSplit()) {
    tab_strip.MoveSplitTo(*split, new_start, pinned, group);
  } else {
    tab_strip.MoveWebContentsAt(start, new_start,
                                /*select_after_move=*/false, group);
  }
#endif
}

int FirefoxGroupIndex(TabListInterface& tab_list,
                      int start,
                      int length,
                      int index) {
  const bool forwards = index > start;
  // The tab after the group, before the group leaves its place.
  const int next = forwards ? index + length : index;
  if (next <= 0 || next >= tab_list.GetTabCount()) {
    return index;
  }
  const std::optional<split_tabs::SplitTabId> split =
      tab_list.GetTab(next)->GetSplit();
  if (!split || tab_list.GetTab(next - 1)->GetSplit() != split) {
    return index;
  }
  return forwards ? index + 1 : index - 1;
}

#if !BUILDFLAG(IS_ANDROID)
int FirefoxInsertionIndex(TabStripModel& tab_strip, int index) {
  if (index <= 0 || index >= tab_strip.count()) {
    return index;
  }
  const std::optional<split_tabs::SplitTabId> split =
      tab_strip.GetTabAtIndex(index)->GetSplit();
  return split && tab_strip.GetTabAtIndex(index - 1)->GetSplit() == split
             ? index + 1
             : index;
}

int MoveFirefoxTabToWindow(BrowserWindowInterface& target,
                           ::tabs::TabInterface& tab,
                           int index) {
  TabStripModel& old_strip =
      *tab.GetBrowserWindowInterface()->GetTabStripModel();
  TabStripModel& new_strip = *target.GetTabStripModel();
  if (&old_strip == &new_strip) {
    // It came with the other tab of its split view.
    return new_strip.GetIndexOfTab(&tab);
  }

  const int pinned_tabs = new_strip.IndexOfFirstNonPinnedTab();
  // In Firefox a tab that opens a new window loses its pin.
  const bool pinned =
      tab.IsPinned() && !new_strip.empty() && index <= pinned_tabs;
  std::optional<tab_groups::TabGroupId> group;
  if (!pinned) {
    index = std::max(index, pinned_tabs);
    if (index < new_strip.count()) {
      group = new_strip.GetTabGroupForTab(index);
    }
  }
  index = FirefoxInsertionIndex(new_strip, index);

  if (const std::optional<split_tabs::SplitTabId> split = tab.GetSplit()) {
    const std::vector<::tabs::TabInterface*> together = FirefoxTabsTogether(
        *TabListInterface::From(tab.GetBrowserWindowInterface()), tab);
    if (const std::optional<tab_groups::TabGroupId> old_group = tab.GetGroup();
        old_group &&
        old_strip.group_model()->GetTabGroup(*old_group)->tab_count() == 2) {
      // DetachSplitTabForInsertion() would leave the group empty, which
      // crashes TabStripModel: Chromium moves such a group as a whole.
      const int start = old_strip.GetIndexOfTab(together[0]);
      old_strip.RemoveFromGroup({start, start + 1});
    }
    std::unique_ptr<DetachedTabCollection> detached =
        old_strip.DetachSplitTabForInsertion(*split);
    if (!new_strip.empty()) {
      // It would become the active tab of the other window.
      detached->active_index_.reset();
    }
    new_strip.InsertDetachedSplitTabAt(std::move(detached), index, pinned,
                                       group);
  } else {
    std::unique_ptr<::tabs::TabModel> detached =
        old_strip.DetachTabAtForInsertion(old_strip.GetIndexOfTab(&tab));
    if (!detached) {
      return -1;
    }
    new_strip.InsertDetachedTabAt(
        index, std::move(detached),
        pinned ? AddTabTypes::ADD_PINNED : AddTabTypes::ADD_NONE, group);
  }
  return new_strip.GetIndexOfTab(&tab);
}

void MoveFirefoxTabGroupToWindow(BrowserWindowInterface& source,
                                 BrowserWindowInterface& target,
                                 const tab_groups::TabGroupId& group,
                                 int index) {
  TabStripModel& new_strip = *target.GetTabStripModel();
  // Saved tab groups must not see the group while it is in no window, as in
  // TabListBridge::MoveTabGroupToWindow().
  std::unique_ptr<tab_groups::ScopedLocalObservationPauser> pauser;
  if (tab_groups::TabGroupSyncService* sync =
          tab_groups::TabGroupSyncServiceFactory::GetForProfile(
              target.GetProfile())) {
    pauser = sync->CreateScopedLocalObserverPauser();
  }
  const ScopedFirefoxActivationHold activation_hold(target.GetProfile());
  std::unique_ptr<DetachedTabCollection> detached =
      source.GetTabStripModel()->DetachTabGroupForInsertion(group);
  detached->active_index_.reset();
  new_strip.InsertDetachedTabGroupAt(std::move(detached),
                                     FirefoxInsertionIndex(new_strip, index));
}
#endif

}  // namespace extensions
