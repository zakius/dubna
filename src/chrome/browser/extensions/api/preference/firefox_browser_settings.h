// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_PREFERENCE_FIREFOX_BROWSER_SETTINGS_H_
#define CHROME_BROWSER_EXTENSIONS_API_PREFERENCE_FIREFOX_BROWSER_SETTINGS_H_

#include <optional>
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

inline constexpr std::string_view kFirefoxCaptivePortalURLKey =
    "captivePortal.canonicalURL";

// Firefox's browserSettings. Each setting is a types.ChromeSetting whose key
// starts "browserSettings." (browser_settings.json), so its get(), set() and
// clear() reach the preference functions, which hand such a key to these
// instead of a pref: a setting may be several prefs here, or one that
// PrefMapping has under Chromium's name. An add-on controls these prefs as
// Chromium's extensions control theirs, until its clear() or its removal. A
// setting without an equal here is only stored (firefox_stored_settings.h), and
// homepageOverride, newTabPageOverride and ftpProtocolEnabled are read-only, as
// in Firefox. On desktop, contextMenuShowEvent isn't one of them: PrefMapping
// has it (firefox_context_menu_show_event.h).
//
// Firefox's privacy settings that Chromium's privacy lacks (privacy.json) go
// the same way, with keys that start "privacy.". An add-on sets cookieConfig
// (firefox_cookie_config.h) and peerConnectionEnabled
// (firefox_peer_connection.h). The others are read-only: globalPrivacyControl
// and httpsOnlyMode as in Firefox, and firstPartyIsolate, resistFingerprinting
// and trackingProtectionMode with the value that describes this browser, since
// an add-on that sets one tells its user of a protection that wouldn't be
// there.
//
// dns.dohSettings goes the same way too: firefox_doh_settings.h. So does the
// read-only captivePortal.canonicalURL (captive_portal_api.h), on desktop.
bool IsFirefoxBrowserSetting(std::string_view key);

// The permission that the setting needs: proxy for dns.dohSettings,
// captivePortal for its canonicalURL, privacy for the privacy settings,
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

// Firefox's message in the add-on's console for a value that set() takes but
// that has a part without effect; none for the others.
std::optional<std::string> FirefoxBrowserSettingWarning(
    std::string_view key,
    const base::Value& value);

// The prefs that an add-on's set() of the setting changes, the one that tells
// who controls it first. Empty for a read-only setting, and where the browser
// has no such pref.
std::vector<std::string> FirefoxBrowserSettingPrefs(const PrefService& prefs,
                                                    std::string_view key);

// Whether the add-on controls the pref, which set() and clear() resolve in
// Firefox: another add-on's or a policy's value may win over its own.
bool AddOnControlsPref(Profile& profile,
                       const ExtensionId& extension_id,
                       const std::string& browser_pref);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_PREFERENCE_FIREFOX_BROWSER_SETTINGS_H_
