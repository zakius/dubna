// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/bindings/firefox_invocation_errors.h"

#include "base/strings/strcat.h"
#include "extensions/renderer/bindings/api_invocation_errors.h"
#include "extensions/renderer/bindings/firefox_schema_view.h"

namespace extensions {

std::string FirefoxInvocationError(v8::Local<v8::Context> context,
                                   std::string_view method_name,
                                   std::string_view expected_signature,
                                   std::string_view error) {
  if (error == api_errors::NoMatchingSignature() &&
      firefox_schema_view::IsFirefoxContext(context)) {
    return base::StrCat({"Incorrect argument types for ", method_name, "."});
  }
  return api_errors::InvocationError(method_name, expected_signature, error);
}

}  // namespace extensions
