// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_TAB_OPENER_H_
#define CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_TAB_OPENER_H_

#include <optional>
#include <string>

class ExtensionFunction;

namespace tabs {
class TabInterface;
}

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): Firefox's openerTabId of
// tabs.update() for `tab`, where -1 clears the opener. A change sends
// tabs.onUpdated with openerTabId to Firefox add-ons. Returns the error, if
// any.
std::optional<std::string> SetFirefoxOpenerTabId(
    const ExtensionFunction& function,
    ::tabs::TabInterface& tab,
    int opener_tab_id);

// The error that SetFirefoxOpenerTabId() would return, if any, without a
// change.
std::optional<std::string> FirefoxOpenerTabIdError(
    const ExtensionFunction& function,
    ::tabs::TabInterface& tab,
    int opener_tab_id);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_TAB_OPENER_H_
