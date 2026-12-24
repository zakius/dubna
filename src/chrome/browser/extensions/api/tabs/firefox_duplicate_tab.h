// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_DUPLICATE_TAB_H_
#define CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_DUPLICATE_TAB_H_

#include <optional>

#include "chrome/common/extensions/api/tabs.h"

class BrowserWindowInterface;
class TabListInterface;

namespace tabs {
class TabInterface;
}

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): Firefox's
// tabs.duplicate(). The duplicate opens right after its original or at the
// index in `properties`, isn't pinned, stays in its original's group, and with
// `active: false` opens in the background. Chromium's duplicate always opens
// active, so the user would see it for a moment, and add-ons would get
// tabs.onActivated twice. Null when Chromium can't
// duplicate the tab.
::tabs::TabInterface* DuplicateTabAsFirefox(
    BrowserWindowInterface& browser,
    TabListInterface& tab_list,
    ::tabs::TabInterface& tab,
    const std::optional<api::tabs::Duplicate::Params::DuplicateProperties>&
        properties);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_DUPLICATE_TAB_H_
