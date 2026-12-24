// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/storage/firefox_persistent_storage.h"

#include "content/public/browser/browser_context.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/common/constants.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/mojom/api_permission_id.mojom-shared.h"
#include "extensions/common/permissions/permissions_data.h"
#include "url/gurl.h"

namespace extensions {

bool HasFirefoxPersistentStorage(content::BrowserContext* context,
                                 const GURL& origin) {
  // What a private window stores goes with it.
  if (!origin.SchemeIs(kExtensionScheme) || context->IsOffTheRecord()) {
    return false;
  }
  const Extension* extension =
      ExtensionRegistry::Get(context)->enabled_extensions().GetByID(
          origin.GetHost());
  return extension && IsFirefoxAddOn(*extension) &&
         extension->permissions_data()->HasAPIPermission(
             mojom::APIPermissionID::kUnlimitedStorage);
}

}  // namespace extensions
