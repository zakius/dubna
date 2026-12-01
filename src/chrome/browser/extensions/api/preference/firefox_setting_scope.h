// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_PREFERENCE_FIREFOX_SETTING_SCOPE_H_
#define CHROME_BROWSER_EXTENSIONS_API_PREFERENCE_FIREFOX_SETTING_SCOPE_H_

#include <optional>
#include <string>

#include "base/values.h"

namespace extensions {

class Extension;

// Firefox's settings (types.Setting in privacy, browserSettings and
// proxy.settings) have only the regular scope. For a Firefox add-on's set()
// or clear() with another scope, the error Firefox rejects it with; none for
// other extensions, which keep Chromium's scopes.
std::optional<std::string> FirefoxSettingScopeError(
    const Extension& extension,
    const base::DictValue& details);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_PREFERENCE_FIREFOX_SETTING_SCOPE_H_
