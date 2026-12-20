// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/messaging/firefox_native_message_error.h"

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "extensions/browser/api/messaging/native_message_host.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/common/extension.h"
#include "extensions/common/extension_set.h"
#include "extensions/common/firefox_add_on.h"

namespace extensions {

bool HasFirefoxNativeMessageErrors(content::BrowserContext* context,
                                   const ExtensionId& id) {
  const Extension* extension =
      ExtensionRegistry::Get(context)->enabled_extensions().GetByID(id);
  return extension && IsFirefoxAddOn(*extension);
}

std::string FirefoxNativeMessageError(const std::string& error,
                                      const std::string& application) {
  if (error == NativeMessageHost::kNotFoundError ||
      error == NativeMessageHost::kForbiddenError ||
      error == NativeMessageHost::kInvalidNameError) {
    return base::StrCat({"No such native application ", application});
  }
  if (error == NativeMessageHost::kFailedToStartError) {
    return "An unexpected error occurred";
  }
  if (error == NativeMessageHost::kHostInputOutputError) {
    return NativeMessageHost::kNativeHostExited;
  }
  return error;
}

std::string FirefoxNativeMessageTooBigError(size_t size, size_t limit) {
  return base::StrCat({"Native application tried to send a message of ",
                       base::NumberToString(size),
                       " bytes, which exceeds the limit of ",
                       base::NumberToString(limit), " bytes."});
}

}  // namespace extensions
