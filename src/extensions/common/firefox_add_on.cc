// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/common/firefox_add_on.h"

#include <string_view>

#include "base/values.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_gecko_id.h"
#include "extensions/common/manifest.h"

namespace extensions {

bool IsFirefoxAddOn(const Extension& extension) {
  return IsFirefoxAddOn(*extension.manifest());
}

bool IsFirefoxAddOn(const Manifest& manifest) {
  return IsFirefoxAddOn(*manifest.value(), manifest.location(),
                        manifest.extension_id());
}

bool IsFirefoxAddOn(const base::DictValue& manifest,
                    mojom::ManifestLocation location,
                    const ExtensionId& extension_id) {
  if (Manifest::IsUnpackedLocation(location)) {
    return IsFirefoxAddOnManifest(manifest);
  }
  std::string_view gecko_id = GeckoId(manifest);
  return !gecko_id.empty() && extension_id == ExtensionIdFromGeckoId(gecko_id);
}

bool IsFirefoxAddOnManifest(const base::DictValue& manifest) {
  return manifest.FindDictByDottedPath("browser_specific_settings.gecko") ||
         manifest.FindDictByDottedPath("applications.gecko");
}

bool IsBuiltInUBlockOrigin(const Extension* extension) {
  return extension &&
         extension->location() == mojom::ManifestLocation::kComponent &&
         Manifest::IsUBlockComponent(extension->id());
}

bool HasFirefoxResponseFilters(const Extension& extension) {
  return IsFirefoxAddOn(extension) || IsBuiltInUBlockOrigin(&extension);
}

}  // namespace extensions
