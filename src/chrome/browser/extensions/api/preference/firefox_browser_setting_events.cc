// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/preference/firefox_browser_setting_events.h"

#include <memory>
#include <string_view>
#include <utility>

#include "base/functional/bind.h"
#include "base/memory/scoped_refptr.h"
#include "base/strings/strcat.h"
#include "base/task/single_thread_task_runner.h"
#include "build/build_config.h"
#include "chrome/browser/extensions/api/preference/firefox_browser_settings.h"
#include "chrome/browser/extensions/api/preference/firefox_doh_settings.h"
#include "chrome/browser/extensions/extension_url_overrides.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/common/pref_names.h"
#include "components/prefs/pref_service.h"
#include "extensions/browser/event_router.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/common/extension.h"
#include "extensions/common/permissions/permissions_data.h"

#if !BUILDFLAG(IS_ANDROID)
#include "components/helium_services/pref_names.h"
#endif

namespace extensions {

namespace {

constexpr std::string_view kHomepage = "browserSettings.homepageOverride";
constexpr std::string_view kNewTabPage = "browserSettings.newTabPageOverride";

// The keys of the settings that change: ftpProtocolEnabled doesn't, and
// PrefMapping has contextMenuShowEvent. Firefox fires no onChange for its
// read-only privacy settings.
constexpr std::string_view kSettings[] = {
    "browserSettings.allowPopupsForUserEvents",
    "browserSettings.cacheEnabled",
    "browserSettings.closeTabsByDoubleClick",
    "browserSettings.colorManagement.mode",
    "browserSettings.colorManagement.useNativeSRGB",
    "browserSettings.colorManagement.useWebRenderCompositor",
    kHomepage,
    "browserSettings.imageAnimationBehavior",
    kNewTabPage,
    "browserSettings.newTabPosition",
    "browserSettings.openBookmarksInNewTabs",
    "browserSettings.openSearchResultsInNewTabs",
    "browserSettings.openUrlbarResultsInNewTabs",
    "browserSettings.overrideContentColorScheme",
    "browserSettings.overrideDocumentColors",
    "browserSettings.useDocumentFonts",
    "browserSettings.verticalTabs",
    "browserSettings.webNotificationsDisabled",
    "browserSettings.zoomFullPage",
    "browserSettings.zoomSiteSpecific",
#if !BUILDFLAG(IS_ANDROID)
    kFirefoxCaptivePortalURLKey,
#endif
    kFirefoxDohSettingsKey,
    "privacy.network.peerConnectionEnabled",
    "privacy.websites.cookieConfig",
};

std::string EventName(std::string_view key) {
  return base::StrCat({"types.ChromeSetting.", key, ".onChange"});
}

// The prefs behind a read-only setting's value; empty for the others.
std::vector<std::string> ReadOnlyPrefs(std::string_view key) {
  if (key == kHomepage) {
    // Android's Settings write these too, as they change its own home page,
    // which is the new tab page while the Home button is off.
    return {prefs::kHomePage, prefs::kHomePageIsNewTabPage,
            prefs::kShowHomeButton};
  }
  if (key == kNewTabPage) {
    return {ExtensionUrlOverrides::kExtensionURLOverrides};
  }
#if !BUILDFLAG(IS_ANDROID)
  if (key == kFirefoxCaptivePortalURLKey) {
    // The prefs that CaptivePortalService follows. A change of the server for
    // the browser's own traffic changes the first.
    return {prefs::kHeliumSchemaVersion,
            prefs::kHeliumConnectivityCheckEnabled};
  }
#endif
  return {};
}

}  // namespace

FirefoxBrowserSettingEvents::FirefoxBrowserSettingEvents(Profile* profile)
    : profile_(profile) {
  const PrefService& prefs = *profile->GetPrefs();
  registrar_.Init(profile->GetPrefs());
  for (std::string_view setting_key : kSettings) {
    const std::string key(setting_key);
    std::vector<std::string> names = ReadOnlyPrefs(key);
    if (names.empty()) {
      names = FirefoxBrowserSettingPrefs(prefs, key);
    } else if (auto setting =
                   GetFirefoxBrowserSetting(*profile, ExtensionId(), key);
               setting.has_value()) {
      read_only_values_[key] = setting->Find("value")->Clone();
    }
    for (const std::string& pref : names) {
      registrar_.Add(
          pref, base::BindRepeating(&FirefoxBrowserSettingEvents::OnPrefChanged,
                                    base::Unretained(this), key));
    }
  }
}

FirefoxBrowserSettingEvents::~FirefoxBrowserSettingEvents() = default;

// static
base::span<const std::string_view> FirefoxBrowserSettingEvents::Keys() {
  return kSettings;
}

// static
std::vector<std::string> FirefoxBrowserSettingEvents::EventNames() {
  std::vector<std::string> names;
  for (std::string_view key : kSettings) {
    names.push_back(EventName(key));
  }
  return names;
}

void FirefoxBrowserSettingEvents::OnPrefChanged(const std::string& key) {
  if (!pending_.insert(key).second) {
    return;
  }
  base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(&FirefoxBrowserSettingEvents::Dispatch,
                                weak_factory_.GetWeakPtr(), key));
}

void FirefoxBrowserSettingEvents::Dispatch(const std::string& key) {
  pending_.erase(key);
  if (auto last = read_only_values_.find(key);
      last != read_only_values_.end()) {
    auto setting = GetFirefoxBrowserSetting(*profile_, ExtensionId(), key);
    if (!setting.has_value() || *setting->Find("value") == last->second) {
      return;
    }
    last->second = setting->Find("value")->Clone();
  }

  EventRouter* router = EventRouter::Get(profile_);
  const std::string event_name = EventName(key);
  for (const scoped_refptr<const Extension>& extension :
       ExtensionRegistry::Get(profile_)->enabled_extensions()) {
    if (!router->ExtensionHasEventListener(extension->id(), event_name) ||
        !extension->permissions_data()->HasAPIPermission(
            FirefoxSettingPermission(key))) {
      continue;
    }
    auto setting = GetFirefoxBrowserSetting(*profile_, extension->id(), key);
    if (!setting.has_value()) {
      continue;
    }
    base::ListValue args;
    args.Append(std::move(*setting));
    router->DispatchEventToExtension(
        extension->id(), std::make_unique<Event>(
                             events::TYPES_CHROME_SETTING_ON_CHANGE, event_name,
                             base::MakeRefCounted<EventArgs>(std::move(args))));
  }
}

}  // namespace extensions
