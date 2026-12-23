// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/preference/firefox_setting_permissions.h"

#include <string>
#include <string_view>

#include "chrome/browser/extensions/api/preference/firefox_browser_setting_events.h"
#include "chrome/browser/extensions/api/preference/firefox_browser_settings.h"
#include "chrome/browser/extensions/pref_mapping.h"
#include "chrome/browser/profiles/profile.h"
#include "components/prefs/pref_service.h"
#include "extensions/browser/extension_prefs_helper.h"
#include "extensions/common/api/types.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/permissions/permission_set.h"

namespace extensions {

FirefoxSettingPermissions::FirefoxSettingPermissions(Profile& profile)
    : profile_(profile) {
  observation_.Observe(PermissionsManager::Get(&profile));
}

FirefoxSettingPermissions::~FirefoxSettingPermissions() = default;

void FirefoxSettingPermissions::OnExtensionPermissionsUpdated(
    const Extension& extension,
    const PermissionSet& permissions,
    PermissionsManager::UpdateReason reason) {
  if (reason != PermissionsManager::UpdateReason::kRemoved ||
      !IsFirefoxAddOn(extension)) {
    return;
  }
  ExtensionPrefsHelper& prefs = *ExtensionPrefsHelper::Get(&*profile_);
  const auto remove = [&](const std::string& pref) {
    prefs.RemoveExtensionControlledPref(
        extension.id(), pref, api::types::ChromeSettingScope::kRegular);
  };
  for (std::string_view key : FirefoxBrowserSettingEvents::Keys()) {
    if (permissions.HasAPIPermission(FirefoxSettingPermission(key))) {
      for (const std::string& pref :
           FirefoxBrowserSettingPrefs(*profile_->GetPrefs(), key)) {
        remove(pref);
      }
    }
  }
  for (const PrefMappingEntry& mapping : PrefMapping::GetMappings()) {
    if (permissions.HasAPIPermission(mapping.write_permission)) {
      remove(mapping.browser_pref);
    }
  }
}

}  // namespace extensions
