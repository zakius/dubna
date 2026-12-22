// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_COMMON_FIREFOX_MESSAGES_PERMISSION_H_
#define EXTENSIONS_COMMON_FIREFOX_MESSAGES_PERMISSION_H_

#include "base/values.h"
#include "extensions/common/extension_id.h"
#include "extensions/common/extension_l10n_util.h"
#include "extensions/common/mojom/manifest.mojom-shared.h"

namespace extensions {

// `permission`, or kFirefoxAddOn when the extension `extension_id` at
// `location` with `manifest` is a Firefox add-on: how to read its messages
// before the Extension exists. `extension_id` is empty when the caller leaves it
// to Extension::Create().
extension_l10n_util::GzippedMessagesPermission FirefoxMessagesPermission(
    extension_l10n_util::GzippedMessagesPermission permission,
    const base::DictValue& manifest,
    mojom::ManifestLocation location,
    const ExtensionId& extension_id);

}  // namespace extensions

#endif  // EXTENSIONS_COMMON_FIREFOX_MESSAGES_PERMISSION_H_
