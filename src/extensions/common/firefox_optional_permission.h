// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_COMMON_FIREFOX_OPTIONAL_PERMISSION_H_
#define EXTENSIONS_COMMON_FIREFOX_OPTIONAL_PERMISSION_H_

#include "extensions/common/mojom/api_permission_id.mojom-shared.h"

namespace extensions {

class Extension;

// Whether the permission may be in a Firefox add-on's optional_permissions
// though Chromium's can't be optional: proxy, which an add-on then asks for
// with permissions.request().
bool IsOptionalForFirefoxAddOn(const Extension& extension,
                               mojom::APIPermissionID permission);

}  // namespace extensions

#endif  // EXTENSIONS_COMMON_FIREFOX_OPTIONAL_PERMISSION_H_
