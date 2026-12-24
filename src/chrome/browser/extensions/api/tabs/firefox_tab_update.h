// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_TAB_UPDATE_H_
#define CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_TAB_UPDATE_H_

#include <optional>
#include <string>

#include "chrome/common/extensions/api/tabs.h"

class ExtensionFunction;

namespace tabs {
class TabInterface;
}

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): the error of a
// tabs.update() whose URL, openerTabId or successorTabId is wrong. The function
// asks before it changes anything: Chromium looks at these only after it has
// switched to the tab, so a rejected call would still move the user there.
std::optional<std::string> FirefoxTabUpdateError(
    const ExtensionFunction& function,
    ::tabs::TabInterface& tab,
    const api::tabs::Update::Params::UpdateProperties& properties);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_TAB_UPDATE_H_
