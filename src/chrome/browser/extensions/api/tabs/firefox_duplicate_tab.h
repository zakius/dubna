// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_DUPLICATE_TAB_H_
#define CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_DUPLICATE_TAB_H_

#include <optional>

#include "chrome/common/extensions/api/tabs.h"

class TabListInterface;

namespace tabs {
class TabInterface;
}

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): what Firefox's
// tabs.duplicate() does with the duplicate that Chromium opened in `tab_list`,
// active and right after its original. A duplicate of a pinned tab isn't
// pinned, `properties` may give it an index, and with `active: false`
// `previously_active` becomes the active tab again.
void PlaceFirefoxDuplicate(
    TabListInterface& tab_list,
    ::tabs::TabInterface& duplicate,
    ::tabs::TabInterface* previously_active,
    const std::optional<api::tabs::Duplicate::Params::DuplicateProperties>&
        properties);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_DUPLICATE_TAB_H_
