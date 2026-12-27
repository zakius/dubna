// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/firefox_technical_data.h"

#include <memory>
#include <string>

#include "base/containers/span.h"
#include "extensions/browser/extension_prefs.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_data_collection.h"
#include "extensions/common/permissions/permission_set.h"

namespace extensions {

void SaveFirefoxTechnicalData(content::BrowserContext* context,
                              const Extension& extension,
                              std::optional<bool> allowed) {
  if (!allowed) {
    return;
  }
  // The three places where PermissionsUpdater keeps an optional permission.
  // Itself it would also tell pages and listeners, for an add-on that isn't
  // installed yet.
  const std::string name(kFirefoxTechnicalData);
  const std::unique_ptr<const PermissionSet> permission =
      CreateFirefoxDataCollectionSet(base::span_from_ref(name));
  ExtensionPrefs* prefs = ExtensionPrefs::Get(context);
  if (*allowed) {
    prefs->AddDesiredActivePermissions(extension.id(), *permission);
    prefs->AddGrantedPermissions(extension.id(), *permission);
    prefs->AddRuntimeGrantedPermissions(extension.id(), *permission);
  } else {
    // An installed add-on of the same ID can have it.
    prefs->RemoveDesiredActivePermissions(extension.id(), *permission);
    prefs->RemoveGrantedPermissions(extension.id(), *permission);
    prefs->RemoveRuntimeGrantedPermissions(extension.id(), *permission);
  }
}

}  // namespace extensions
