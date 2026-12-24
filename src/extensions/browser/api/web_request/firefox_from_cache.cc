// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/api/web_request/firefox_from_cache.h"

#include "extensions/browser/api/web_request/permission_helper.h"
#include "extensions/browser/api/web_request/web_request_api_constants.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/common/extension.h"
#include "extensions/common/extension_set.h"
#include "extensions/common/firefox_add_on.h"

namespace extensions {

void AddFirefoxFromCache(bool from_cache,
                         const PermissionHelper* permission_helper,
                         const ExtensionId& extension_id,
                         base::DictValue& details) {
  const Extension* extension =
      permission_helper->extension_registry()->enabled_extensions().GetByID(
          extension_id);
  if (extension && IsFirefoxAddOn(*extension)) {
    details.Set(extension_web_request_api_constants::kFromCache, from_cache);
  }
}

}  // namespace extensions
