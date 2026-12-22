// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/common/firefox_messages_permission.h"

#include <string>

#include "components/crx_file/id_util.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/firefox_gecko_id.h"
#include "extensions/common/manifest_constants.h"

namespace extensions {

namespace {

// The ID that Extension::Create() gives an extension with `manifest` when its
// caller has none: from its key, which an installed .xpi has too, or else from
// its Gecko ID.
ExtensionId IdFromManifest(const base::DictValue& manifest) {
  const std::string* key = manifest.FindString(manifest_keys::kPublicKey);
  if (!key) {
    return ExtensionIdFromGeckoId(GeckoId(manifest));
  }
  std::string key_bytes;
  return Extension::ParsePEMKeyBytes(*key, &key_bytes)
             ? crx_file::id_util::GenerateId(key_bytes)
             : ExtensionId();
}

}  // namespace

extension_l10n_util::GzippedMessagesPermission FirefoxMessagesPermission(
    extension_l10n_util::GzippedMessagesPermission permission,
    const base::DictValue& manifest,
    mojom::ManifestLocation location,
    const ExtensionId& extension_id) {
  const ExtensionId id =
      extension_id.empty() ? IdFromManifest(manifest) : extension_id;
  return IsFirefoxAddOn(manifest, location, id)
             ? extension_l10n_util::GzippedMessagesPermission::kFirefoxAddOn
             : permission;
}

}  // namespace extensions
