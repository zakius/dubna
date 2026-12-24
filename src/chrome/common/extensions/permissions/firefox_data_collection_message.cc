// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/common/extensions/permissions/firefox_data_collection_message.h"

#include <string>
#include <string_view>
#include <vector>

#include "base/containers/fixed_flat_map.h"
#include "base/strings/string_util.h"
#include "chrome/grit/oganesson_strings.h"
#include "extensions/common/permissions/api_permission_set.h"
#include "extensions/common/permissions/permission_message.h"
#include "ui/base/l10n/l10n_util.h"

namespace extensions {

PermissionMessage FirefoxDataCollectionFormatter::GetPermissionMessage(
    const PermissionIDSet& permissions) const {
  static constexpr auto kNames =
      base::MakeFixedFlatMap<std::u16string_view, int>({
          {u"authenticationInfo", IDS_FIREFOX_DATA_AUTHENTICATION},
          {u"bookmarksInfo", IDS_FIREFOX_DATA_BOOKMARKS},
          {u"browsingActivity", IDS_FIREFOX_DATA_BROWSING_ACTIVITY},
          {u"financialAndPaymentInfo", IDS_FIREFOX_DATA_FINANCIAL},
          {u"healthInfo", IDS_FIREFOX_DATA_HEALTH},
          {u"locationInfo", IDS_FIREFOX_DATA_LOCATION},
          {u"personalCommunications", IDS_FIREFOX_DATA_COMMUNICATIONS},
          {u"personallyIdentifyingInfo", IDS_FIREFOX_DATA_IDENTIFYING},
          {u"searchTerms", IDS_FIREFOX_DATA_SEARCH_TERMS},
          {u"technicalAndInteraction", IDS_FIREFOX_DATA_TECHNICAL},
          {u"websiteActivity", IDS_FIREFOX_DATA_WEBSITE_ACTIVITY},
          {u"websiteContent", IDS_FIREFOX_DATA_WEBSITE_CONTENT},
      });
  std::vector<std::u16string> names;
  for (const std::u16string& name : permissions.GetAllPermissionParameters()) {
    names.push_back(l10n_util::GetStringUTF16(kNames.at(name)));
  }
  return PermissionMessage(
      l10n_util::GetStringFUTF16(IDS_FIREFOX_DATA_COLLECTION_PROMPT_WARNING,
                                 base::JoinString(names, u", ")),
      permissions);
}

}  // namespace extensions
