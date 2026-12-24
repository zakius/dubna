// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_MOVE_TABS_H_
#define CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_MOVE_TABS_H_

#include <optional>
#include <string>
#include <vector>

#include "base/functional/function_ref.h"

class ExtensionFunction;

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
// private and normal windows. `move_tab` does each move, with Chromium's
// checks. Returns false after an error: `error` then says why, or `move_tab`
// already did.
bool MoveTabsAsFirefox(ExtensionFunction& function,
                       const std::vector<int>& tab_ids,
                       std::optional<int> window_id,
                       int index,
                       FirefoxMoveTab move_tab,
                       std::string* error);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_MOVE_TABS_H_
