// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/common/firefox_optional_permission.h"

#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"

namespace extensions {

bool IsOptionalForFirefoxAddOn(const Extension& extension,
                               mojom::APIPermissionID permission) {
  return permission == mojom::APIPermissionID::kProxy &&
         IsFirefoxAddOn(extension);
}

}  // namespace extensions
