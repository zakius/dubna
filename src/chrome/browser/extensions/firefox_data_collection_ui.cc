// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/firefox_data_collection_ui.h"

#include <algorithm>
#include <memory>
#include <utility>
#include <vector>

#include "base/containers/fixed_flat_map.h"
#include "base/containers/span.h"
#include "base/functional/callback_helpers.h"
#include "base/strings/utf_string_conversions.h"
#include "chrome/common/extensions/api/developer_private.h"
#include "chrome/grit/oganesson_strings.h"
#include "extensions/browser/install_prompt_data.h"
#include "extensions/browser/permissions/permissions_updater.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/firefox_data_collection.h"
#include "extensions/common/manifest_handlers/permissions_parser.h"
#include "extensions/common/permissions/permission_message.h"
#include "extensions/common/permissions/permission_set.h"
#include "extensions/common/permissions/permissions_data.h"
#include "ui/base/l10n/l10n_util.h"

namespace extensions {

namespace developer = api::developer_private;

namespace {

// The data collection permissions that the user can give and take back, in the
// manifest's order. None for an extension that isn't a Firefox add-on.
std::vector<std::string> OptionalNames(const Extension& extension) {
  const std::vector<std::string> optional = GetFirefoxDataCollection(
      PermissionsParser::GetOptionalPermissions(&extension));
  if (optional.empty()) {
    return {};
  }
  std::vector<std::string> names = GetManifestDataCollection(extension);
  std::erase_if(names, [&](const std::string& name) {
    return !std::ranges::contains(optional, name);
  });
  return names;
}

}  // namespace

bool AsksForTechnicalData(const InstallPromptData& prompt) {
  const Extension* extension = prompt.extension();
  return prompt.type() == InstallPromptData::INSTALL_PROMPT && extension &&
         IsFirefoxAddOn(*extension) &&
         IsOptionalFirefoxDataCollection(*extension, kFirefoxTechnicalData);
}

std::u16string FirefoxDataCollectionLabel(std::string_view name) {
  static constexpr auto kLabels =
      base::MakeFixedFlatMap<std::string_view, int>({
          {"authenticationInfo", IDS_FIREFOX_SHARE_AUTHENTICATION},
          {"bookmarksInfo", IDS_FIREFOX_SHARE_BOOKMARKS},
          {"browsingActivity", IDS_FIREFOX_SHARE_BROWSING_ACTIVITY},
          {"financialAndPaymentInfo", IDS_FIREFOX_SHARE_FINANCIAL},
          {"healthInfo", IDS_FIREFOX_SHARE_HEALTH},
          {"locationInfo", IDS_FIREFOX_SHARE_LOCATION},
          {"personalCommunications", IDS_FIREFOX_SHARE_COMMUNICATIONS},
          {"personallyIdentifyingInfo", IDS_FIREFOX_SHARE_IDENTIFYING},
          {"searchTerms", IDS_FIREFOX_SHARE_SEARCH_TERMS},
          {"technicalAndInteraction", IDS_FIREFOX_SHARE_TECHNICAL},
          {"websiteActivity", IDS_FIREFOX_SHARE_WEBSITE_ACTIVITY},
          {"websiteContent", IDS_FIREFOX_SHARE_WEBSITE_CONTENT},
      });
  return l10n_util::GetStringUTF16(kLabels.at(name));
}

void AddNoDataCollectionLine(const Extension* extension,
                             InstallPromptData& prompt) {
  if (!extension || prompt.type() != InstallPromptData::INSTALL_PROMPT ||
      !SaysNoFirefoxDataCollection(*extension)) {
    return;
  }
  PermissionMessages line;
  line.emplace_back(l10n_util::GetStringUTF16(IDS_FIREFOX_DATA_NONE),
                    PermissionIDSet());
  prompt.AddPermissionMessages(line);
}

void AddFirefoxDataPermissions(const Extension& extension,
                               developer::ExtensionInfo& info) {
  const std::vector<std::string> names = OptionalNames(extension);
  if (names.empty()) {
    if (SaysNoFirefoxDataCollection(extension)) {
      developer::Permission line;
      line.message = l10n_util::GetStringUTF8(IDS_FIREFOX_DATA_NONE);
      info.permissions.simple_permissions.push_back(std::move(line));
    }
    return;
  }
  const std::vector<std::string> granted = GetFirefoxDataCollection(
      extension.permissions_data()->active_permissions());
  info.firefox_data_permissions.emplace();
  for (const std::string& name : names) {
    developer::FirefoxDataPermission permission;
    permission.name = name;
    permission.label = base::UTF16ToUTF8(FirefoxDataCollectionLabel(name));
    permission.granted = std::ranges::contains(granted, name);
    info.firefox_data_permissions->push_back(std::move(permission));
  }
}

void SetFirefoxDataPermission(
    content::BrowserContext* context,
    const Extension& extension,
    const developer::FirefoxDataPermissionUpdate& update) {
  if (!std::ranges::contains(OptionalNames(extension), update.name)) {
    return;
  }
  const std::unique_ptr<const PermissionSet> permission =
      CreateFirefoxDataCollectionSet(base::span_from_ref(update.name));
  PermissionsUpdater updater(context);
  if (update.granted) {
    updater.GrantOptionalPermissions(extension, *permission, base::DoNothing());
  } else {
    // Hard: it also leaves what was granted, so that an update of the add-on
    // that requires it asks the user.
    updater.RevokeOptionalPermissions(extension, *permission,
                                      PermissionsUpdater::RemoveType::kHard,
                                      base::DoNothing());
  }
}

}  // namespace extensions
