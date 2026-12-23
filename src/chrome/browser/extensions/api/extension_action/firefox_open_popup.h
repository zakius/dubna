// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_EXTENSION_ACTION_FIREFOX_OPEN_POPUP_H_
#define CHROME_BROWSER_EXTENSIONS_API_EXTENSION_ACTION_FIREFOX_OPEN_POPUP_H_

#include <string>

#include "base/values.h"

class BrowserWindowInterface;
class ExtensionFunction;

namespace extensions {

// Firefox's error for a popup over another panel.
inline constexpr char kFirefoxPanelIsOpen[] =
    "openPopup() cannot be called while another panel is open";

// Firefox add-ons (dubna's webextensions/README.md): when Firefox refuses to
// open a popup. Each function returns Firefox's error, or "" when the popup may
// open.

// For `function`, a Firefox add-on's action.openPopup() or
// browserAction.openPopup(), called with `args`. Its window, the one with the
// options' windowId or the top normal window, must be the focused one, the
// action must be enabled and have a popup in that window's active tab, and no
// panel may be open there.
// "" thus also means that the window is the active one, which is the only one
// where Chromium opens a popup.
std::string FirefoxOpenPopupError(ExtensionFunction& function,
                                  const base::ListValue& args);

// For any popup of a Firefox add-on in `window`: Firefox opens none over
// another panel, which is a menu or a bubble, another add-on's popup and a
// permission prompt among them. What only shows while the pointer is over
// something, such as a tab's hover card, is no panel. On Android this is always
// "": its menus and prompts aren't views.
std::string FirefoxOpenPanelError(BrowserWindowInterface& window);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_EXTENSION_ACTION_FIREFOX_OPEN_POPUP_H_
