// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/preference/firefox_stored_settings.h"

#include <algorithm>
#include <utility>

#include "base/containers/fixed_flat_map.h"
#include "base/strings/strcat.h"
#include "base/values.h"
#include "chrome/common/firefox_peer_connection.h"
#include "components/prefs/pref_registry_simple.h"

namespace extensions {

namespace {

// A click may open a pop-up, bookmarks and results open in the current tab, and
// zoom takes the whole page and is remembered for the site.
constexpr auto kBooleans = base::MakeFixedFlatMap<std::string_view, bool>({
    {"allowPopupsForUserEvents", true},
    {"cacheEnabled", true},
    {"closeTabsByDoubleClick", false},
    {"colorManagement.useNativeSRGB", false},
    {"colorManagement.useWebRenderCompositor", false},
    {"openBookmarksInNewTabs", false},
    {"openSearchResultsInNewTabs", false},
    {"openUrlbarResultsInNewTabs", false},
    {"useDocumentFonts", true},
    {"zoomFullPage", true},
    {"zoomSiteSpecific", true},
});

// Chromium manages the colors of every image, and pages follow the browser's
// light or dark mode.
constexpr std::string_view kColorManagementMode = "colorManagement.mode";
constexpr std::string_view kColorManagementModes[] = {"full", "off",
                                                      "tagged_only"};
constexpr std::string_view kColorScheme = "overrideContentColorScheme";
constexpr std::string_view kColorSchemes[] = {"auto", "dark", "light"};

std::string PrefName(std::string_view name) {
  return base::StrCat({"firefox_add_ons.browser_settings.", name});
}

}  // namespace

void RegisterFirefoxStoredSettings(PrefRegistrySimple* registry) {
  for (const auto& [name, default_value] : kBooleans) {
    registry->RegisterBooleanPref(PrefName(name), default_value);
  }
  registry->RegisterStringPref(PrefName(kColorManagementMode),
                               kColorManagementModes[0]);
  registry->RegisterStringPref(PrefName(kColorScheme), kColorSchemes[0]);
  registry->RegisterStringPref(kFirefoxCookieBehavior, std::string());
  registry->RegisterBooleanPref(kFirefoxPeerConnectionEnabled, true);
  registry->RegisterDictionaryPref(kFirefoxDohSettings);
}

void RegisterFirefoxSettingsLocalState(PrefRegistrySimple* registry) {
  registry->RegisterDictionaryPref(kFirefoxDohState);
}

std::string FirefoxStoredSettingPref(std::string_view name) {
  if (kBooleans.contains(name) || name == kColorManagementMode ||
      name == kColorScheme) {
    return PrefName(name);
  }
  return std::string();
}

std::optional<base::Value> FirefoxStoredSettingValue(std::string_view name,
                                                     const base::Value& value) {
  if (kBooleans.contains(name)) {
    return value.is_bool() ? std::optional(value.Clone()) : std::nullopt;
  }
  if (!value.is_string()) {
    return std::nullopt;
  }
  std::string_view choice = value.GetString();
  if (name == kColorManagementMode) {
    if (!std::ranges::contains(kColorManagementModes, choice)) {
      return std::nullopt;
    }
  } else {
    // Firefox's older names for "auto".
    if (choice == "system" || choice == "browser") {
      choice = "auto";
    }
    if (!std::ranges::contains(kColorSchemes, choice)) {
      return std::nullopt;
    }
  }
  return base::Value(choice);
}

}  // namespace extensions
