// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/bindings/firefox_invocation_errors.h"

#include "base/strings/strcat.h"
#include "extensions/renderer/bindings/api_invocation_errors.h"
#include "extensions/renderer/bindings/firefox_schema_view.h"
#include "gin/arguments.h"
#include "gin/converter.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"

namespace extensions {

void ThrowInvocationError(v8::Local<v8::Context> context,
                          std::string_view method_name,
                          std::string_view expected_signature,
                          std::string_view error,
                          gin::Arguments& call) {
  if (error == api_errors::NoMatchingSignature() &&
      firefox_schema_view::IsFirefoxContext(context)) {
    v8::Isolate* isolate = call.isolate();
    isolate->ThrowException(v8::Exception::Error(gin::StringToV8(
        isolate,
        base::StrCat({"Incorrect argument types for ", method_name, "."}))));
    return;
  }
  call.ThrowTypeError(
      api_errors::InvocationError(method_name, expected_signature, error));
}

}  // namespace extensions
