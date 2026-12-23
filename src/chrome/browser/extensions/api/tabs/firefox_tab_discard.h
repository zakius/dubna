// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_TAB_DISCARD_H_
#define CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_TAB_DISCARD_H_

#include <optional>
#include <string>
#include <vector>

#include "base/functional/callback_forward.h"

namespace content {
class BrowserContext;
}  // namespace content

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): tabs.discard() as in
// Firefox. Each tab of `tab_ids` is unloaded and stays the same tab with the
// same ID. The active tab of a window, a tab already discarded and one that
// never had a page stay as they are, without an error.
//
// A tab whose page is still on its way is discarded once that navigation has
// finished: before that, the tab's history lacks the page, so the tab
// couldn't load it later. `done` runs when every tab is dealt with, possibly
// before this returns.
//
// Returns Firefox's error if one of the IDs is no tab's. Then no tab is
// discarded, and `done` doesn't run.
std::optional<std::string> DiscardFirefoxTabs(
    content::BrowserContext& browser_context,
    const std::vector<int>& tab_ids,
    bool include_incognito,
    base::OnceClosure done);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_TAB_DISCARD_H_
