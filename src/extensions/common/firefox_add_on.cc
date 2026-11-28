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
  const base::DictValue& value = *manifest.value();
  if (Manifest::IsUnpackedLocation(manifest.location())) {
    return IsFirefoxAddOnManifest(value);
  }
  std::string_view gecko_id = GeckoId(value);
  return !gecko_id.empty() &&
         manifest.extension_id() == ExtensionIdFromGeckoId(gecko_id);
}

bool IsFirefoxAddOnManifest(const base::DictValue& manifest) {
  return manifest.FindDictByDottedPath("browser_specific_settings.gecko") ||
         manifest.FindDictByDottedPath("applications.gecko");
}

}  // namespace extensions
