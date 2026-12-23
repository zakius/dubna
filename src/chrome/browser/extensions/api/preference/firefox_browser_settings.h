// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_PREFERENCE_FIREFOX_BROWSER_SETTINGS_H_
#define CHROME_BROWSER_EXTENSIONS_API_PREFERENCE_FIREFOX_BROWSER_SETTINGS_H_

#include <string>
#include <string_view>
#include <vector>

#include "base/types/expected.h"
#include "base/values.h"
#include "extensions/common/extension_id.h"
#include "extensions/common/mojom/api_permission_id.mojom-shared.h"

class PrefService;
class Profile;

namespace extensions {

// Firefox's browserSettings. Each setting is a types.ChromeSetting whose key
// starts "browserSettings." (browser_settings.json), so its get(), set() and
// clear() reach the preference functions, which hand such a key to these
// instead of a pref: a setting may be several prefs here, or one that
// PrefMapping has under Chromium's name. An add-on controls these prefs as
// Chromium's extensions control theirs, until its clear() or its removal. A
// setting without an equal here is only stored (firefox_stored_settings.h), and
// homepageOverride, newTabPageOverride and ftpProtocolEnabled are read-only, as
// in Firefox. Firefox's privacy.network.peerConnectionEnabled (privacy.json)
// goes the same way, read-only, and is always true. On desktop,
// contextMenuShowEvent isn't one of them: PrefMapping has it
// (firefox_context_menu_show_event.h).
bool IsFirefoxBrowserSetting(std::string_view key);

// The permission that the setting needs: privacy for the privacy setting,
// browserSettings for the others.
mojom::APIPermissionID FirefoxSettingPermission(std::string_view key);

// get()'s result, {value, levelOfControl}, for the add-on, with the value as
// Firefox gives it. A failure of these is Firefox's error.
base::expected<base::DictValue, std::string> GetFirefoxBrowserSetting(
    Profile& profile,
    const ExtensionId& extension_id,
    std::string_view key);

// set()'s result: whether the add-on controls the setting now.
base::expected<bool, std::string> SetFirefoxBrowserSetting(
    Profile& profile,
    const ExtensionId& extension_id,
    std::string_view key,
    const base::Value& value);

// clear()'s result: whether the add-on controlled the setting.
base::expected<bool, std::string> ClearFirefoxBrowserSetting(
    Profile& profile,
    const ExtensionId& extension_id,
    std::string_view key);

// The prefs that an add-on's set() of the setting changes, by its name without
// "browserSettings.", the one that tells who controls it first. Empty for a
// read-only setting, and where the browser has no such pref.
std::vector<std::string> FirefoxBrowserSettingPrefs(const PrefService& prefs,
                                                    std::string_view name);

// Whether the add-on controls the pref, which set() and clear() resolve in
// Firefox: another add-on's or a policy's value may win over its own.
bool AddOnControlsPref(Profile& profile,
                       const ExtensionId& extension_id,
                       const std::string& browser_pref);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_PREFERENCE_FIREFOX_BROWSER_SETTINGS_H_
