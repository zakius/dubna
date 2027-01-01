// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/preference/firefox_browser_settings.h"

#include <optional>
#include <string>
#include <utility>

#include "base/check_op.h"
#include "build/build_config.h"
#include "chrome/browser/accessibility/page_colors_controller.h"
#include "chrome/browser/content_settings/host_content_settings_map_factory.h"
#include "chrome/browser/extensions/api/preference/firefox_cookie_config.h"
#include "chrome/browser/extensions/api/preference/firefox_doh_settings.h"
#include "chrome/browser/extensions/api/preference/firefox_setting_error.h"
#include "chrome/browser/extensions/api/preference/firefox_stored_settings.h"
#include "chrome/browser/extensions/extension_url_overrides.h"
#include "chrome/browser/extensions/preference/preference_helpers.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/common/firefox_peer_connection.h"
#include "chrome/common/pref_names.h"
#include "chrome/common/webui_url_constants.h"
#include "components/content_settings/core/browser/host_content_settings_map.h"
#include "components/content_settings/core/browser/website_settings_info.h"
#include "components/content_settings/core/browser/website_settings_registry.h"
#include "components/prefs/pref_service.h"
#include "extensions/browser/extension_pref_value_map.h"
#include "extensions/browser/extension_pref_value_map_factory.h"
#include "extensions/browser/extension_prefs_helper.h"
#include "extensions/common/api/types.h"
#include "url/gurl.h"

#if BUILDFLAG(IS_ANDROID)
#include "chrome/browser/extensions/api/preference/firefox_home_page.h"
#else
#include "chrome/browser/captive_portal/captive_portal_service_factory.h"
#include "components/captive_portal/content/captive_portal_service.h"
#endif

namespace extensions {

namespace {

constexpr std::string_view kPrefix = "browserSettings.";
constexpr std::string_view kPrivacyPrefix = "privacy.";
#if !BUILDFLAG(IS_ANDROID)
// On desktop, Chromium's preference functions handle it, through PrefMapping
// (firefox_context_menu_show_event.h).
constexpr std::string_view kContextMenuShowEvent =
    "browserSettings.contextMenuShowEvent";
#endif
constexpr std::string_view kCookieConfig = "websites.cookieConfig";
constexpr std::string_view kPeerConnectionEnabled =
    "network.peerConnectionEnabled";

// oganesson's tab behavior prefs (its docs/tab-behavior.md), its equals of
// Firefox's browser.tabs.insertAfterCurrent and insertRelatedAfterCurrent.
// Browsers that don't register them open tabs as Chromium does.
constexpr char kNewTabNextToActive[] = "helium.browser.new_tab_next_to_active";
constexpr char kTabLinkPosition[] = "oganesson.tabs.link_position";
constexpr int kTabLinksAfterCurrent = 1;
constexpr int kTabLinksAtEnd = 2;

// Helium's layout of the browser window, on desktop.
constexpr char kLayout[] = "helium.browser.layout";
constexpr int kClassicLayout = 0;
constexpr int kVerticalLayout = 2;

// Helium's signal to sites not to sell or share data, which tennessine lacks.
constexpr char kGlobalPrivacyControl[] = "helium.global_privacy_control";

// The number the user chose for a pref, under any that an add-on sets, or the
// pref's default.
int UserChoice(const PrefService& prefs, const std::string& pref) {
  const base::Value* value = prefs.GetUserPrefValue(pref);
  return value ? value->GetInt() : prefs.GetDefaultPrefValue(pref)->GetInt();
}

const std::string& NotificationsPref() {
  return content_settings::WebsiteSettingsRegistry::GetInstance()
      ->Get(ContentSettingsType::NOTIFICATIONS)
      ->default_value_pref_name();
}

std::string NewTabPosition(const PrefService& prefs) {
  const PrefService::Preference* next_to_active =
      prefs.FindPreference(kNewTabNextToActive);
  if (next_to_active &&
      next_to_active->GetValue()->GetIfBool().value_or(false)) {
    return "afterCurrent";
  }
  const PrefService::Preference* links = prefs.FindPreference(kTabLinkPosition);
  if (links && links->GetValue()->GetIfInt() == kTabLinksAtEnd) {
    return "atEnd";
  }
  return "relatedAfterCurrent";
}

// Chromium's accessibilityFeatures.animationPolicy ("allowed", "once" or
// "none"), which desktop Android doesn't register.
std::string ImageAnimationBehavior(const PrefService& prefs) {
  const PrefService::Preference* policy =
      prefs.FindPreference(prefs::kAnimationPolicy);
  if (policy) {
    const std::string& value = policy->GetValue()->GetString();
    if (value == "once" || value == "none") {
      return value;
    }
  }
  return "normal";
}

// Chromium's page colors, which desktop Android doesn't register: forced
// colors follow the system's high contrast theme, or never or always apply.
std::string OverrideDocumentColors(const PrefService& prefs) {
  const PrefService::Preference* page_colors =
      prefs.FindPreference(prefs::kRequestedPageColors);
  const int requested = page_colors
                            ? page_colors->GetValue()->GetInt()
                            : std::to_underlying(PageColors::kNoPreference);
  if (requested == std::to_underlying(PageColors::kOff)) {
    return "never";
  }
  if (requested == std::to_underlying(PageColors::kNoPreference) ||
      prefs.GetBoolean(prefs::kApplyPageColorsOnlyOnIncreasedContrast)) {
    return "high-contrast-only";
  }
  return "always";
}

bool VerticalTabs(const PrefService& prefs) {
  const PrefService::Preference* layout = prefs.FindPreference(kLayout);
  return layout && layout->GetValue()->GetIfInt() == kVerticalLayout;
}

// Firefox's httpsOnlyMode in Chromium's "Always use secure connections", which
// warns before a page without HTTPS: everywhere, or in private windows alone.
std::string HttpsOnlyMode(const PrefService& prefs) {
  if (prefs.GetBoolean(prefs::kHttpsOnlyModeEnabled)) {
    return "always";
  }
  return prefs.GetBoolean(prefs::kHttpsFirstModeIncognito) ? "private_browsing"
                                                           : "never";
}

// The value of the setting, by its name without its prefix; none for a name
// that isn't a setting.
std::optional<base::Value> CurrentValue(Profile& profile,
                                        std::string_view name) {
  const PrefService& prefs = *profile.GetPrefs();
  if (name == kFirefoxDohSettingsKey) {
    return base::Value(CurrentFirefoxDohSettings(profile));
  }
  if (const std::string stored = FirefoxStoredSettingPref(name);
      !stored.empty()) {
    return prefs.GetValue(stored).Clone();
  }
  if (name == "homepageOverride") {
#if BUILDFLAG(IS_ANDROID)
    const GURL home = AndroidHomePage();
#else
    const GURL home = profile.GetHomePage();
#endif
    // The new tab page by Firefox's name for it, about:newtab, which Firefox
    // gives when the user sets it as the home page (its default home page,
    // about:home, has no page here). Chromium's URL would be the page of an
    // add-on that overrides the new tab page, so one that opens the home
    // page there (New Tab Homepage) opened itself again, forever, in
    // whichever tab was active; such an add-on stops at about:newtab.
    if (home.is_empty() || home == GURL(chrome::kChromeUINewTabURL)) {
      return base::Value("about:newtab");
    }
    return base::Value(home.spec());
  }
  if (name == "newTabPageOverride") {
    // An add-on's chrome_url_overrides page, or the browser's own, by
    // Firefox's name for it.
    GURL new_tab(chrome::kChromeUINewTabURL);
    return base::Value(
        ExtensionUrlOverrides::HandleChromeURLOverride(&new_tab, &profile)
            ? new_tab.spec()
            : "about:newtab");
  }
  if (name == "newTabPosition") {
    return base::Value(NewTabPosition(prefs));
  }
  if (name == "imageAnimationBehavior") {
    return base::Value(ImageAnimationBehavior(prefs));
  }
  if (name == "webNotificationsDisabled") {
    return base::Value(
        HostContentSettingsMapFactory::GetForProfile(&profile)
            ->GetDefaultContentSetting(ContentSettingsType::NOTIFICATIONS) ==
        CONTENT_SETTING_BLOCK);
  }
  if (name == "overrideDocumentColors") {
    return base::Value(OverrideDocumentColors(prefs));
  }
  if (name == "contextMenuShowEvent") {
    // Android, where the menu opens on a long press and set() does nothing,
    // as in Firefox for Android. On desktop, an add-on sets it
    // (firefox_context_menu_show_event.h).
    return base::Value("mousedown");
  }
  if (name == "verticalTabs") {
    return base::Value(VerticalTabs(prefs));
  }
  if (name == "ftpProtocolEnabled") {
    return base::Value(false);
  }
#if !BUILDFLAG(IS_ANDROID)
  if (name == kFirefoxCaptivePortalURLKey) {
    const captive_portal::CaptivePortalService* service =
        CaptivePortalServiceFactory::GetForProfile(&profile);
    return base::Value(service && service->enabled()
                           ? service->test_url().spec()
                           : std::string());
  }
#endif
  if (name == kCookieConfig) {
    return base::Value(FirefoxCookieConfig(profile));
  }
  if (name == "network.globalPrivacyControl") {
    const PrefService::Preference* pref =
        prefs.FindPreference(kGlobalPrivacyControl);
    return base::Value(pref && pref->GetValue()->GetBool());
  }
  if (name == "network.httpsOnlyMode") {
    return base::Value(HttpsOnlyMode(prefs));
  }
  if (name == kPeerConnectionEnabled) {
    return base::Value(prefs.GetBoolean(kFirefoxPeerConnectionEnabled));
  }
  if (name == "websites.firstPartyIsolate" ||
      name == "websites.resistFingerprinting") {
    // Chromium keeps a site's storage and network state apart for each top
    // site, but not all that Firefox's setting does, such as cookies, and
    // Helium's noise against fingerprinting isn't Firefox's protection either.
    return base::Value(false);
  }
  if (name == "websites.trackingProtectionMode") {
    // Only add-ons, such as the bundled uBlock Origin, block trackers.
    return base::Value("never");
  }
  return std::nullopt;
}

// The add-on whose home page or new tab page the read-only setting `name`
// gives; empty for the browser's own or the user's, and for any other setting.
ExtensionId PageOwner(Profile& profile, std::string_view name) {
  if (name == "homepageOverride" && profile.GetPrefs()
                                        ->FindPreference(prefs::kHomePage)
                                        ->IsExtensionControlled()) {
    return ExtensionPrefValueMapFactory::GetForBrowserContext(&profile)
        ->GetExtensionControllingPref(prefs::kHomePage);
  }
  if (name == "newTabPageOverride") {
    const Extension* add_on = ExtensionUrlOverrides::GetExtensionControllingURL(
        GURL(chrome::kChromeUINewTabURL), &profile);
    return add_on ? add_on->id() : ExtensionId();
  }
  return ExtensionId();
}

// What the setting's prefs (FirefoxBrowserSettingPrefs(), in its order) are for
// `value`; empty for a value that Firefox refuses.
std::vector<base::Value> PrefValues(const PrefService& prefs,
                                    std::string_view name,
                                    const base::Value& value) {
  std::vector<base::Value> values;
  if (!FirefoxStoredSettingPref(name).empty()) {
    if (std::optional<base::Value> stored =
            FirefoxStoredSettingValue(name, value)) {
      values.push_back(std::move(*stored));
    }
    return values;
  }
  if (name == "webNotificationsDisabled") {
    if (value.is_bool()) {
      values.emplace_back(static_cast<int>(
          value.GetBool() ? CONTENT_SETTING_BLOCK : CONTENT_SETTING_ASK));
    }
    return values;
  }
  if (name == "verticalTabs") {
    if (value.is_bool()) {
      // Off is the user's own layout, unless that has vertical tabs.
      const int user_layout = UserChoice(prefs, kLayout);
      const int horizontal =
          user_layout == kVerticalLayout ? kClassicLayout : user_layout;
      values.emplace_back(value.GetBool() ? kVerticalLayout : horizontal);
    }
    return values;
  }
  if (name == kPeerConnectionEnabled) {
    if (value.is_bool()) {
      values.push_back(value.Clone());
    }
    return values;
  }
  if (name == kCookieConfig) {
    if (value.is_dict()) {
      values = FirefoxCookieConfigPrefValues(prefs, value.GetDict());
    }
    return values;
  }
  const std::string* choice = value.GetIfString();
  if (!choice) {
    return values;
  }
  if (name == "imageAnimationBehavior") {
    if (*choice == "normal") {
      values.emplace_back("allowed");
    } else if (*choice == "once" || *choice == "none") {
      values.emplace_back(*choice);
    }
    return values;
  }
  if (name == "newTabPosition") {
    if (*choice == "relatedAfterCurrent") {
      // The user's own place for links near the current tab, if any.
      const int links = UserChoice(prefs, kTabLinkPosition);
      values.emplace_back(false);
      values.emplace_back(links == kTabLinksAtEnd ? kTabLinksAfterCurrent
                                                  : links);
    } else if (*choice == "afterCurrent" || *choice == "atEnd") {
      values.emplace_back(*choice == "afterCurrent");
      values.emplace_back(kTabLinksAtEnd);
    }
    return values;
  }
  if (name == "overrideDocumentColors") {
    // The user's theme for page colors; Firefox has the user's own colors,
    // black on white unless changed.
    const int user_colors = UserChoice(prefs, prefs::kRequestedPageColors);
    const bool has_theme =
        user_colors != std::to_underlying(PageColors::kNoPreference) &&
        user_colors != std::to_underlying(PageColors::kOff);
    if (*choice == "never") {
      values.emplace_back(std::to_underlying(PageColors::kOff));
      values.emplace_back(false);
    } else if (*choice == "always") {
      values.emplace_back(has_theme ? user_colors
                                    : std::to_underlying(PageColors::kWhite));
      values.emplace_back(false);
    } else if (*choice == "high-contrast-only") {
      values.emplace_back(has_theme
                              ? user_colors
                              : std::to_underlying(PageColors::kNoPreference));
      values.emplace_back(true);
    }
  }
  return values;
}

// The setting's name, its key without its prefix; dns.dohSettings and
// captivePortal.canonicalURL have none.
std::string_view SettingName(std::string_view key) {
  if (key == kFirefoxDohSettingsKey || key == kFirefoxCaptivePortalURLKey) {
    return key;
  }
  return key.substr(key.starts_with(kPrefix) ? kPrefix.size()
                                             : kPrivacyPrefix.size());
}

// Firefox's error for every call of a setting that it keeps for its own
// add-ons, or that Firefox for Android hasn't.
std::optional<std::string> AccessError(std::string_view name) {
  if (name == "network.tlsVersionRestriction") {
    return "tlsVersionRestriction can be set by privileged extensions only.";
  }
#if BUILDFLAG(IS_ANDROID)
  if (name == kFirefoxDohSettingsKey) {
    return "dns.dohSettings is not supported on android.";
  }
  if (name == "closeTabsByDoubleClick") {
    return "android is not a supported platform for the closeTabsByDoubleClick "
           "setting.";
  }
  if (name == "verticalTabs") {
    return "android is not a supported platform for verticalTabs.";
  }
#endif
  return std::nullopt;
}

}  // namespace

bool IsFirefoxBrowserSetting(std::string_view key) {
#if !BUILDFLAG(IS_ANDROID)
  if (key == kContextMenuShowEvent) {
    return false;
  }
#endif
  return key.starts_with(kPrefix) || key.starts_with(kPrivacyPrefix) ||
         key == kFirefoxDohSettingsKey || key == kFirefoxCaptivePortalURLKey;
}

mojom::APIPermissionID FirefoxSettingPermission(std::string_view key) {
  if (key == kFirefoxDohSettingsKey) {
    return mojom::APIPermissionID::kProxy;
  }
  if (key == kFirefoxCaptivePortalURLKey) {
    return mojom::APIPermissionID::kCaptivePortal;
  }
  if (key.starts_with(kPrivacyPrefix)) {
    return mojom::APIPermissionID::kPrivacy;
  }
  return mojom::APIPermissionID::kBrowserSettings;
}

base::expected<base::DictValue, std::string> GetFirefoxBrowserSetting(
    Profile& profile,
    const ExtensionId& extension_id,
    std::string_view key) {
  const std::string_view name = SettingName(key);
  if (std::optional<std::string> error = AccessError(name)) {
    return base::unexpected(std::move(*error));
  }
  std::optional<base::Value> value = CurrentValue(profile, name);
  if (!value) {
    return base::unexpected("An unexpected error occurred");
  }
  const std::vector<std::string> prefs =
      FirefoxBrowserSettingPrefs(*profile.GetPrefs(), key);
  std::string level = "not_controllable";
  if (!prefs.empty()) {
    level = preference_helpers::GetLevelOfControl(
        &profile, extension_id, prefs.front(), /*incognito=*/false);
  } else if (const ExtensionId owner = PageOwner(profile, name);
             !owner.empty()) {
    level = owner == extension_id ? "controlled_by_this_extension"
                                  : "controlled_by_other_extensions";
  }
  if (key == kFirefoxDohSettingsKey) {
    level = FirefoxDohLevelOfControl(profile, std::move(level));
  }
  return base::DictValue()
      .Set("value", std::move(*value))
      .Set("levelOfControl", level);
}

base::expected<bool, std::string> SetFirefoxBrowserSetting(
    Profile& profile,
    const ExtensionId& extension_id,
    std::string_view key,
    const base::Value& value) {
  const std::string_view name = SettingName(key);
  if (std::optional<std::string> error = AccessError(name)) {
    return base::unexpected(std::move(*error));
  }
  const std::vector<std::string> prefs =
      FirefoxBrowserSettingPrefs(*profile.GetPrefs(), key);
  if (prefs.empty()) {
    return false;
  }
  std::vector<base::Value> values;
  if (key == kFirefoxDohSettingsKey) {
    base::expected<base::DictValue, std::string> config =
        FirefoxDohConfig(profile, extension_id, value);
    if (!config.has_value()) {
      return base::unexpected(std::move(config.error()));
    }
    values.emplace_back(std::move(*config));
  } else {
    values = PrefValues(*profile.GetPrefs(), name, value);
  }
  if (values.empty()) {
    return base::unexpected(FirefoxInvalidValueError(&value, name));
  }
  CHECK_EQ(prefs.size(), values.size());
  for (size_t i = 0; i < prefs.size(); ++i) {
    ExtensionPrefsHelper::Get(&profile)->SetExtensionControlledPref(
        extension_id, prefs[i], api::types::ChromeSettingScope::kRegular,
        std::move(values[i]));
  }
  const bool controlled =
      AddOnControlsPref(profile, extension_id, prefs.front());
  if (key == kFirefoxDohSettingsKey && controlled) {
    ApplyFirefoxDohSettings(profile);
  }
  return controlled;
}

base::expected<bool, std::string> ClearFirefoxBrowserSetting(
    Profile& profile,
    const ExtensionId& extension_id,
    std::string_view key) {
  const std::string_view name = SettingName(key);
  if (std::optional<std::string> error = AccessError(name)) {
    return base::unexpected(std::move(*error));
  }
  const std::vector<std::string> prefs =
      FirefoxBrowserSettingPrefs(*profile.GetPrefs(), key);
  if (prefs.empty()) {
    return false;
  }
  const bool controlled =
      AddOnControlsPref(profile, extension_id, prefs.front());
  for (const std::string& pref : prefs) {
    ExtensionPrefsHelper::Get(&profile)->RemoveExtensionControlledPref(
        extension_id, pref, api::types::ChromeSettingScope::kRegular);
  }
  return controlled;
}

std::optional<std::string> FirefoxBrowserSettingWarning(
    std::string_view key,
    const base::Value& value) {
  if (SettingName(key) == kCookieConfig && value.is_dict() &&
      value.GetDict().FindBool("nonPersistentCookies")) {
    return "'nonPersistentCookies' has been deprecated and it has no effect "
           "anymore.";
  }
  if (key == kFirefoxDohSettingsKey && value.is_dict() &&
      value.GetDict().contains("excludedDomains")) {
    return "'excludedDomains' of dns.dohSettings has no effect in this "
           "browser.";
  }
  return std::nullopt;
}

std::vector<std::string> FirefoxBrowserSettingPrefs(const PrefService& prefs,
                                                    std::string_view key) {
  const std::string_view name = SettingName(key);
  std::vector<std::string> names;
  if (name == kFirefoxDohSettingsKey) {
    names = {kFirefoxDohSettings};
  } else if (name == "imageAnimationBehavior") {
    names = {prefs::kAnimationPolicy};
  } else if (name == "newTabPosition") {
    names = {kNewTabNextToActive, kTabLinkPosition};
  } else if (name == "overrideDocumentColors") {
    names = {prefs::kRequestedPageColors,
             prefs::kApplyPageColorsOnlyOnIncreasedContrast};
  } else if (name == "verticalTabs") {
    names = {kLayout};
  } else if (name == "webNotificationsDisabled") {
    names = {NotificationsPref()};
  } else if (name == kCookieConfig) {
    names = FirefoxCookieConfigPrefs();
  } else if (name == kPeerConnectionEnabled) {
    names = {kFirefoxPeerConnectionEnabled};
  } else if (std::string stored = FirefoxStoredSettingPref(name);
             !stored.empty()) {
    names = {std::move(stored)};
  }
  for (const std::string& pref : names) {
    if (!prefs.FindPreference(pref)) {
      return {};
    }
  }
  return names;
}

bool AddOnControlsPref(Profile& profile,
                       const ExtensionId& extension_id,
                       const std::string& browser_pref) {
  return preference_helpers::GetLevelOfControl(
             &profile, extension_id, browser_pref, /*incognito=*/false) ==
         std::string_view("controlled_by_this_extension");
}

}  // namespace extensions
