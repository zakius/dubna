// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_PREFERENCE_FIREFOX_STORED_SETTINGS_H_
#define CHROME_BROWSER_EXTENSIONS_API_PREFERENCE_FIREFOX_STORED_SETTINGS_H_

#include <optional>
#include <string>
#include <string_view>

class PrefRegistrySimple;

namespace base {
class Value;
}

namespace extensions {

// Firefox's browserSettings that this browser has no equal for, such as
// zoomFullPage. An add-on may set one, and get() gives its value back until its
// clear() or its removal, as in Firefox, but nothing else reads it: an add-on
// that checks set()'s result or the value works on, where one told "no" shows
// its user an error. Each setting has a pref that add-ons control, whose
// default is what Chromium does.
void RegisterFirefoxStoredSettings(PrefRegistrySimple* registry);

// The pref of the setting, by its name without "browserSettings."; empty for a
// setting that isn't one of these.
std::string FirefoxStoredSettingPref(std::string_view name);

// What the setting's pref is for an add-on's value; none for a value that
// Firefox refuses.
std::optional<base::Value> FirefoxStoredSettingValue(std::string_view name,
                                                     const base::Value& value);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_PREFERENCE_FIREFOX_STORED_SETTINGS_H_
