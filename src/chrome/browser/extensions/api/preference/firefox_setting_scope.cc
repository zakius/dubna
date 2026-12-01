// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/preference/firefox_setting_scope.h"

#include "base/strings/strcat.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"

namespace extensions {

std::optional<std::string> FirefoxSettingScopeError(
    const Extension& extension,
    const base::DictValue& details) {
  if (!IsFirefoxAddOn(extension)) {
    return std::nullopt;
  }
  const std::string* scope = details.FindString("scope");
  if (!scope || *scope == "regular") {
    return std::nullopt;
  }
  return base::StrCat(
      {"Firefox does not support the ", *scope, " settings scope."});
}

}  // namespace extensions
