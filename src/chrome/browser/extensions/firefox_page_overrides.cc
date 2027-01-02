// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/firefox_page_overrides.h"

#include "chrome/browser/extensions/settings_api_helpers.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/extensions/controlled_home_dialog_controller.h"
#include "chrome/common/pref_names.h"
#include "chrome/common/url_constants.h"
#include "components/prefs/pref_service.h"
#include "components/url_formatter/url_fixer.h"
#include "extensions/browser/extension_prefs.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/browser/firefox_private_page.h"
#include "extensions/common/constants.h"
#include "extensions/common/extension.h"
#include "extensions/common/extension_set.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/manifest_handlers/incognito_info.h"
#include "url/gurl.h"

namespace extensions {

std::optional<GURL> FirefoxPrivateHomePage(Profile& profile) {
  const Extension* add_on =
      GetExtensionOverridingHomepage(profile.GetOriginalProfile());
  if (!add_on || !IsFirefoxAddOn(*add_on)) {
    return std::nullopt;
  }
  // The private windows' prefs leave out the add-ons that aren't allowed there.
  const PrefService& prefs = *profile.GetPrefs();
  const GURL home = url_formatter::FixupURL(prefs.GetString(prefs::kHomePage));
  if (prefs.GetBoolean(prefs::kHomePageIsNewTabPage) || !home.is_valid()) {
    return chrome::ChromeUINewTabURLAsGURL();
  }
  if (home.SchemeIs(kExtensionScheme)) {
    const Extension* owner =
        ExtensionRegistry::Get(&profile)->enabled_extensions().GetByID(
            home.GetHost());
    if (!owner || (!IncognitoInfo::IsSplitMode(owner) &&
                   !OpensInFirefoxPrivateTab(owner, home, &profile))) {
      return chrome::ChromeUINewTabURLAsGURL();
    }
  }
  return home;
}

GURL FirefoxNewWindowPage(Profile& profile) {
  if (profile.IsOffTheRecord() || !HasFirefoxHomePage(profile)) {
    return GURL();
  }
  bool kept = false;
  ExtensionPrefs::Get(&profile)->ReadPrefAsBoolean(
      GetExtensionOverridingHomepage(&profile)->id(),
      ControlledHomeDialogController::kAcknowledgedPreference, &kept);
  return kept ? profile.GetHomePage() : GURL();
}

bool HasFirefoxHomePage(Profile& profile) {
  const Extension* add_on = GetExtensionOverridingHomepage(&profile);
  return add_on && IsFirefoxAddOn(*add_on);
}

bool HasFirefoxNewTabPage(Profile& profile) {
  const Extension* add_on = GetExtensionOverridingNewTabPage(&profile);
  return add_on && IsFirefoxAddOn(*add_on);
}

}  // namespace extensions
