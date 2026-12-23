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
//
// Of Firefox's privacy settings only a part of cookieConfig is stored. An
// add-on that stores resistFingerprinting would tell its user of a protection
// that this browser doesn't give, so the ones without an equal are read-only
// (firefox_browser_settings.h).
void RegisterFirefoxStoredSettings(PrefRegistrySimple* registry);

// The same for the browser's Local State.
void RegisterFirefoxSettingsLocalState(PrefRegistrySimple* registry);

// The add-on's cookieConfig behavior where this browser's cookie settings are
// stricter than it (firefox_cookie_config.h); empty for the others.
inline constexpr char kFirefoxCookieBehavior[] =
    "firefox_add_ons.privacy.cookie_behavior";

// An add-on's dns.dohSettings, Firefox's DoHConfig, in its profile; and in
// Local State, whose value is the browser's now, and the user's own
// (firefox_doh_settings.h).
inline constexpr char kFirefoxDohSettings[] =
    "firefox_add_ons.dns.doh_settings";
inline constexpr char kFirefoxDohState[] = "firefox_add_ons.dns.doh_state";

// The pref of the setting, by its name without "browserSettings."; empty for a
// setting that isn't one of these.
std::string FirefoxStoredSettingPref(std::string_view name);

// What the setting's pref is for an add-on's value; none for a value that
// Firefox refuses.
std::optional<base::Value> FirefoxStoredSettingValue(std::string_view name,
                                                     const base::Value& value);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_PREFERENCE_FIREFOX_STORED_SETTINGS_H_
