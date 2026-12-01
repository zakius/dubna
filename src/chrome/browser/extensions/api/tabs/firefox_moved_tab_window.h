// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_MOVED_TAB_WINDOW_H_
#define CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_MOVED_TAB_WINDOW_H_

#include <optional>
#include <string>

#include "chrome/common/extensions/api/windows.h"

class ExtensionFunction;

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): Firefox's
// windows.create() with a tabId makes a window of the tab's private mode, as
// a private tab can only move to a private window. Chromium makes a normal
// window unless `incognito` says otherwise, then refuses to move a private
// tab there. For a Firefox add-on's `create_data` with a tabId, this sets an
// absent `incognito` to the tab's mode, before `function` decides the
// window's profile, and gives Firefox's error when `incognito` differs. An
// unknown tab is left to the move's own error.
std::optional<std::string> SetFirefoxMovedTabIncognito(
    const ExtensionFunction& function,
    std::optional<api::windows::Create::Params::CreateData>& create_data);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_MOVED_TAB_WINDOW_H_
