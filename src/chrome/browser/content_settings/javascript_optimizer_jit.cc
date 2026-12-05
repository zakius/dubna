// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/content_settings/javascript_optimizer_jit.h"

#include "components/content_settings/core/browser/host_content_settings_map.h"
#include "components/content_settings/core/common/content_settings.h"
#include "content/public/browser/child_process_security_policy.h"
#include "url/gurl.h"

namespace javascript_optimizer_jit {

bool IsJitOffForSite(HostContentSettingsMap* map, const GURL& site_url) {
  if (!map) {
    return false;
  }
  if (site_url.is_empty()) {
    content_settings::ProviderType provider;
    return map->GetDefaultContentSetting(
               ContentSettingsType::JAVASCRIPT_OPTIMIZER, &provider) ==
               CONTENT_SETTING_BLOCK &&
           content_settings::GetSettingSourceFromProviderType(provider) ==
               content_settings::SettingSource::kUser;
  }
  if (!content::ChildProcessSecurityPolicy::GetInstance()->IsWebSafeScheme(
          site_url.GetScheme())) {
    return false;
  }
  content_settings::SettingInfo info;
  return map->GetContentSetting(site_url, site_url,
                                ContentSettingsType::JAVASCRIPT_OPTIMIZER,
                                &info) == CONTENT_SETTING_BLOCK &&
         info.source == content_settings::SettingSource::kUser;
}

}  // namespace javascript_optimizer_jit
