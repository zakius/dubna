// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/common/firefox_settings_overrides.h"

#include <string>
#include <utility>

#include "base/strings/string_util.h"
#include "build/build_config.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/manifest.h"
#include "extensions/common/manifest_constants.h"
#include "extensions/common/manifest_handlers/permissions_parser.h"
#include "extensions/common/permissions/api_permission.h"
#include "extensions/common/permissions/api_permission_set.h"
#include "extensions/common/permissions/manifest_permission_set.h"
#include "extensions/common/permissions/permission_set.h"
#include "extensions/common/url_pattern_set.h"
#include "url/origin.h"

namespace extensions {

void KeepFirefoxSettingsOverrides(const Manifest& manifest,
                                  base::DictValue& available) {
  const base::DictValue* overrides =
      manifest.value()->FindDict(manifest_keys::kSettingsOverride);
  if (overrides && !available.contains(manifest_keys::kSettingsOverride) &&
      IsFirefoxAddOn(manifest)) {
    available.Set(manifest_keys::kSettingsOverride, overrides->Clone());
  }
}

std::optional<GURL> FirefoxHomePage(const Extension& add_on,
                                    std::string_view homepage) {
  std::string one_url;
  base::ReplaceChars(homepage, "|", "%7C", &one_url);
  const GURL url = add_on.url().Resolve(one_url);
  if (!url.is_valid()) {
    return std::nullopt;
  }
  if (url.SchemeIsHTTPOrHTTPS()) {
    return url;
  }
#if !BUILDFLAG(IS_ANDROID)
  // tennessine's Home button takes web pages only.
  if (url::IsSameOriginWith(url, add_on.url())) {
    return url;
  }
#endif
  return std::nullopt;
}

std::unique_ptr<const PermissionSet> WithFirefoxHomePage(
    const Extension& add_on,
    std::unique_ptr<const PermissionSet> granted) {
#if !BUILDFLAG(IS_ANDROID)
  if (IsFirefoxAddOn(add_on)) {
    for (const APIPermission* permission :
         PermissionsParser::GetRequiredPermissions(&add_on).apis()) {
      if (permission->id() == mojom::APIPermissionID::kHomepage) {
        APIPermissionSet home_page;
        home_page.insert(permission->Clone());
        return PermissionSet::CreateUnion(
            *granted,
            PermissionSet(std::move(home_page), ManifestPermissionSet(),
                          URLPatternSet(), URLPatternSet()));
      }
    }
  }
#endif
  return granted;
}

}  // namespace extensions
