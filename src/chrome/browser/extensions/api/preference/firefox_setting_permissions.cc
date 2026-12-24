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
#include "extensions/common/permissions/permissions_data.h"

namespace extensions {

namespace {

// Drops the settings that `extension` set with the permissions in `lost`.
void RemoveSettings(Profile& profile,
                    const Extension& extension,
                    const PermissionSet& lost) {
  ExtensionPrefsHelper& prefs = *ExtensionPrefsHelper::Get(&profile);
  const auto remove = [&](const std::string& pref) {
    prefs.RemoveExtensionControlledPref(
        extension.id(), pref, api::types::ChromeSettingScope::kRegular);
  };
  for (std::string_view key : FirefoxBrowserSettingEvents::Keys()) {
    if (lost.HasAPIPermission(FirefoxSettingPermission(key))) {
      for (const std::string& pref :
           FirefoxBrowserSettingPrefs(*profile.GetPrefs(), key)) {
        remove(pref);
      }
    }
  }
  for (const PrefMappingEntry& mapping : PrefMapping::GetMappings()) {
    if (lost.HasAPIPermission(mapping.write_permission)) {
      remove(mapping.browser_pref);
    }
  }
}

}  // namespace

FirefoxSettingPermissions::FirefoxSettingPermissions(Profile& profile)
    : profile_(profile) {
  observation_.Observe(PermissionsManager::Get(&profile));
  registry_observation_.Observe(ExtensionRegistry::Get(&profile));
}

FirefoxSettingPermissions::~FirefoxSettingPermissions() = default;

void FirefoxSettingPermissions::OnExtensionPermissionsUpdated(
    const Extension& extension,
    const PermissionSet& permissions,
    PermissionsManager::UpdateReason reason) {
  if (reason == PermissionsManager::UpdateReason::kRemoved &&
      IsFirefoxAddOn(extension)) {
    RemoveSettings(*profile_, extension, permissions);
  }
}

void FirefoxSettingPermissions::OnExtensionWillBeInstalled(
    content::BrowserContext* browser_context,
    const Extension* extension,
    bool is_update,
    const std::string& old_name) {
  // The registry still has the old version.
  const Extension* old_version = ExtensionRegistry::Get(browser_context)
                                     ->GetInstalledExtension(extension->id());
  old_permissions_ =
      old_version && IsFirefoxAddOn(*extension)
          ? old_version->permissions_data()->active_permissions().Clone()
          : nullptr;
}

void FirefoxSettingPermissions::OnExtensionInstalled(
    content::BrowserContext* browser_context,
    const Extension* extension,
    bool is_update) {
  if (!old_permissions_) {
    return;
  }
  RemoveSettings(*profile_, *extension,
                 *PermissionSet::CreateDifference(
                     *old_permissions_,
                     extension->permissions_data()->active_permissions()));
  old_permissions_.reset();
}

}  // namespace extensions
