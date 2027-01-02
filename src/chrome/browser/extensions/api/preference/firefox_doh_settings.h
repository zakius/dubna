// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_PREFERENCE_FIREFOX_DOH_SETTINGS_H_
#define CHROME_BROWSER_EXTENSIONS_API_PREFERENCE_FIREFOX_DOH_SETTINGS_H_

#include <string>
#include <string_view>
#include <vector>

#include "base/types/expected.h"
#include "base/values.h"
#include "components/prefs/pref_change_registrar.h"
#include "extensions/common/extension_id.h"

class Profile;

namespace extensions {

// Firefox's dns.dohSettings, the browser's DNS over HTTPS ("secure DNS").
//
// Secure DNS is the whole browser's, in Local State, where add-ons control no
// prefs. So an add-on's set() goes to a pref of its profile
// (kFirefoxDohSettings), which add-ons control as any other: the last installed
// one wins, and a disabled or removed one gives way. FirefoxDohSettings brings
// the value of that pref to Local State, keeps the user's own secure DNS beside
// it (kFirefoxDohState), and puts it back when no add-on has a value.
//
// As in Firefox, what the user changes in Settings meanwhile stays, also after
// the add-on is gone, until an add-on calls set() again. When add-ons of two
// profiles set it, the last set() wins.
//
// Firefox for Android refuses the setting, and so does
// firefox_browser_settings.cc there.
inline constexpr std::string_view kFirefoxDohSettingsKey = "dns.dohSettings";

class FirefoxDohSettings {
 public:
  // Follows the pref of `profile`, which outlives this.
  explicit FirefoxDohSettings(Profile& profile);
  FirefoxDohSettings(const FirefoxDohSettings&) = delete;
  FirefoxDohSettings& operator=(const FirefoxDohSettings&) = delete;
  ~FirefoxDohSettings();

 private:
  PrefChangeRegistrar registrar_;
};

// What kFirefoxDohSettings is for the value of an add-on's set(), or Firefox's
// error: without access to private windows, while a policy sets secure DNS, and
// for a value that Firefox refuses.
base::expected<base::DictValue, std::string> FirefoxDohConfig(
    Profile& profile,
    const ExtensionId& extension_id,
    const base::Value& value);

// After a set() of an add-on that controls the setting: its value applies even
// if it is the one the pref had, over the user's change and another profile's.
void ApplyFirefoxDohSettings(Profile& profile);

// Firefox's value for get(): the add-on's, while secure DNS is as it set it.
base::DictValue CurrentFirefoxDohSettings(Profile& profile);

// `level`, an add-on's level of control over the profile's pref, for the
// browser: a policy or another profile's add-on may have secure DNS.
std::string FirefoxDohLevelOfControl(Profile& profile, std::string level);

// The domains of the add-on's value that the system's DNS resolves, each with
// its subdomains; none once the user or a policy changed secure DNS. They
// follow kFirefoxDohState and the secure DNS prefs.
std::vector<std::string> FirefoxDohExcludedDomains();

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_PREFERENCE_FIREFOX_DOH_SETTINGS_H_
