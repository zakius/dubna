// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/common/firefox_css_origin.h"

#include <string>

#include "base/strings/string_util.h"
#include "base/values.h"
#include "extensions/common/api/extension_types.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/manifest.h"

namespace extensions {

api::extension_types::CSSOrigin FirefoxContentScriptCssOrigin(
    const Extension& extension,
    size_t index) {
  if (!IsFirefoxAddOn(extension)) {
    return api::extension_types::CSSOrigin::kNone;
  }
  const base::ListValue* scripts =
      extension.manifest()->available_values().FindList("content_scripts");
  const std::string* origin =
      (*scripts)[index].GetDict().FindString("css_origin");
  return origin && base::EqualsCaseInsensitiveASCII(*origin, "user")
             ? api::extension_types::CSSOrigin::kUser
             : api::extension_types::CSSOrigin::kNone;
}

}  // namespace extensions
