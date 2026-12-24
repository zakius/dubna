// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_MOVE_TABS_H_
#define CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_MOVE_TABS_H_

#include <optional>
#include <string>
#include <vector>

#include "base/functional/function_ref.h"
#include "build/build_config.h"

class BrowserWindowInterface;
class ExtensionFunction;
class TabListInterface;
class TabStripModel;

namespace tab_groups {
class TabGroupId;
}

namespace tabs {
class TabInterface;
}

namespace extensions {

// Moves the tab to the index in its window or in the call's windowId, and
// returns the index it got, or nullopt after an error.
using FirefoxMoveTab =
    base::FunctionRef<std::optional<int>(int tab_id, int index)>;

// Firefox add-ons (dubna's webextensions/README.md): the order of Firefox's
// tabs.move(). It counts the index in each window by itself, keeps the moved
// tabs next to each other in the order of `tab_ids`, moves nothing when an ID
// is unknown, and skips a tab that would end up on the wrong side of the
// pinned tabs, the only tab of its window, and a tab that would change between
// private and normal windows. A split view moves as one: its tabs swap when the
// call asks for that, and it ends when the call puts other tabs between them.
// `move_tab` does each move, with Chromium's checks. Returns the IDs of the
// tabs that moved, or nullopt after an error: `error` then says why, or
// `move_tab` already did.
std::optional<std::vector<int>> MoveTabsAsFirefox(
    ExtensionFunction& function,
    const std::vector<int>& tab_ids,
    std::optional<int> window_id,
    int index,
    FirefoxMoveTab move_tab,
    std::string* error);

// The tab, or the two tabs of its split view in their order.
std::vector<::tabs::TabInterface*> FirefoxTabsTogether(
    TabListInterface& tab_list,
    ::tabs::TabInterface& tab);

// Firefox's moveTabTo(): the tab, with its split view, takes the place of the
// tab at `index` and joins that tab's group or leaves its own. It never gets
// between the tabs of another split view. Chromium would end both split views.
void MoveFirefoxTab(TabListInterface& tab_list,
                    ::tabs::TabInterface& tab,
                    int index);

// Where a tab group that starts at `start` goes for tabGroups.move() to
// `index`: next to a split view instead of between its tabs, which would end
// it.
int FirefoxGroupIndex(TabListInterface& tab_list,
                      int start,
                      int length,
                      int index);

#if !BUILDFLAG(IS_ANDROID)
// Where a new tab goes instead of between the two tabs of a split view.
int FirefoxInsertionIndex(TabStripModel& tab_strip, int index);

// Firefox's adoptTab() and adoptSplitView(): moves the tab, with its split
// view, to another window. It stays pinned among pinned tabs, and joins the
// group of the tab at `index`. Chromium unpins it, refuses the middle of a
// group and ends the split view. Returns the tab's index.
int MoveFirefoxTabToWindow(BrowserWindowInterface& target,
                           ::tabs::TabInterface& tab,
                           int index);

// Firefox's adoptTabGroup(): the active tab of the other window stays active.
// Chromium activates the group's tab there if it was active in its old window.
void MoveFirefoxTabGroupToWindow(BrowserWindowInterface& source,
                                 BrowserWindowInterface& target,
                                 const tab_groups::TabGroupId& group,
                                 int index);
#endif

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_MOVE_TABS_H_
