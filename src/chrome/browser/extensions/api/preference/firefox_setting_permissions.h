// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_PREFERENCE_FIREFOX_SETTING_PERMISSIONS_H_
#define CHROME_BROWSER_EXTENSIONS_API_PREFERENCE_FIREFOX_SETTING_PERMISSIONS_H_

#include "base/memory/raw_ref.h"
#include "base/scoped_observation.h"
#include "extensions/browser/permissions_manager.h"

class Profile;

namespace extensions {

// A Firefox add-on that loses a permission (permissions.remove(), or the user
// in chrome://extensions) loses the settings it set with it, as in Firefox:
// proxy.settings and dns.dohSettings with proxy, and those of privacy and
// browserSettings. Other extensions' stay, as in Chromium.
class FirefoxSettingPermissions : public PermissionsManager::Observer {
 public:
  explicit FirefoxSettingPermissions(Profile& profile);
  FirefoxSettingPermissions(const FirefoxSettingPermissions&) = delete;
  FirefoxSettingPermissions& operator=(const FirefoxSettingPermissions&) =
      delete;
  ~FirefoxSettingPermissions() override;

  // PermissionsManager::Observer:
  void OnExtensionPermissionsUpdated(
      const Extension& extension,
      const PermissionSet& permissions,
      PermissionsManager::UpdateReason reason) override;

 private:
  const raw_ref<Profile> profile_;
  base::ScopedObservation<PermissionsManager, PermissionsManager::Observer>
      observation_{this};
};

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_PREFERENCE_FIREFOX_SETTING_PERMISSIONS_H_
