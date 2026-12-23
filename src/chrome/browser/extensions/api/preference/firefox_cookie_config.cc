// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/preference/firefox_cookie_config.h"

#include <utility>

#include "chrome/browser/content_settings/host_content_settings_map_factory.h"
#include "chrome/browser/extensions/api/preference/firefox_stored_settings.h"
#include "chrome/browser/profiles/profile.h"
#include "components/content_settings/core/browser/cookie_settings.h"
#include "components/content_settings/core/browser/host_content_settings_map.h"
#include "components/content_settings/core/browser/website_settings_info.h"
#include "components/content_settings/core/browser/website_settings_registry.h"
#include "components/content_settings/core/common/pref_names.h"
#include "components/prefs/pref_service.h"

namespace extensions {

namespace {

using content_settings::CookieControlsMode;

const std::string& SiteCookiesPref() {
  return content_settings::WebsiteSettingsRegistry::GetInstance()
      ->Get(ContentSettingsType::COOKIES)
      ->default_value_pref_name();
}

bool BlocksThirdPartyCookies(const PrefService& prefs) {
  return prefs.GetInteger(prefs::kCookieControlsMode) ==
         std::to_underlying(CookieControlsMode::kBlockThirdParty);
}

std::string Behavior(Profile& profile) {
  if (HostContentSettingsMapFactory::GetForProfile(&profile)
          ->GetDefaultContentSetting(ContentSettingsType::COOKIES) ==
      CONTENT_SETTING_BLOCK) {
    return "reject_all";
  }
  const PrefService& prefs = *profile.GetPrefs();
  if (!BlocksThirdPartyCookies(prefs)) {
    return "allow_all";
  }
  const std::string& stored = prefs.GetString(kFirefoxCookieBehavior);
  return stored.empty() ? "reject_third_party" : stored;
}

}  // namespace

base::DictValue FirefoxCookieConfig(Profile& profile) {
  // Firefox's nonPersistentCookies has no effect any more, and is always false.
  return base::DictValue()
      .Set("behavior", Behavior(profile))
      .Set("nonPersistentCookies", false);
}

std::vector<std::string> FirefoxCookieConfigPrefs() {
  return {prefs::kCookieControlsMode, SiteCookiesPref(),
          kFirefoxCookieBehavior};
}

std::vector<base::Value> FirefoxCookieConfigPrefValues(
    const PrefService& prefs,
    const base::DictValue& config) {
  const std::string& site_cookies = SiteCookiesPref();
  // The user's own choice to keep cookies only for the session stays: a
  // behavior doesn't say how long cookies are kept.
  const base::Value* user_choice = prefs.GetUserPrefValue(site_cookies);
  const bool for_session =
      user_choice && user_choice->GetInt() == CONTENT_SETTING_SESSION_ONLY;
  int site_setting =
      for_session ? CONTENT_SETTING_SESSION_ONLY : CONTENT_SETTING_ALLOW;
  CookieControlsMode mode = CookieControlsMode::kBlockThirdParty;
  std::string stored;

  const std::string* behavior = config.FindString("behavior");
  if (behavior && *behavior == "allow_all") {
    mode = CookieControlsMode::kOff;
  } else if (behavior && *behavior == "reject_all") {
    site_setting = CONTENT_SETTING_BLOCK;
  } else if (behavior &&
             (*behavior == "allow_visited" || *behavior == "reject_trackers" ||
              *behavior == "reject_trackers_and_partition_foreign")) {
    stored = *behavior;
  } else if (!behavior || *behavior != "reject_third_party") {
    // Firefox takes no behavior, or one it doesn't know, as its default.
    mode = static_cast<CookieControlsMode>(
        prefs.GetDefaultPrefValue(prefs::kCookieControlsMode)->GetInt());
  }

  std::vector<base::Value> values;
  values.emplace_back(std::to_underlying(mode));
  values.emplace_back(site_setting);
  values.emplace_back(std::move(stored));
  return values;
}

}  // namespace extensions
