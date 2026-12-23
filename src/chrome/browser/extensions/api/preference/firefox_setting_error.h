// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_PREFERENCE_FIREFOX_SETTING_ERROR_H_
#define CHROME_BROWSER_EXTENSIONS_API_PREFERENCE_FIREFOX_SETTING_ERROR_H_

#include <string>
#include <string_view>

namespace base {
class Value;
}

namespace extensions {

// Firefox's error for a value that a setting refuses, which shows the value as
// JavaScript would: "undefined is not a valid value for autoConfigUrl." for
// none.
std::string FirefoxInvalidValueError(const base::Value* value,
                                     std::string_view name);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_PREFERENCE_FIREFOX_SETTING_ERROR_H_
