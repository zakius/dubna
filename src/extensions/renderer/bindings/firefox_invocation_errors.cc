// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/bindings/firefox_invocation_errors.h"

#include <string>

#include "base/strings/strcat.h"
#include "extensions/renderer/api/public_suffix_util.h"
#include "extensions/renderer/bindings/api_invocation_errors.h"
#include "extensions/renderer/bindings/firefox_schema_view.h"
#include "gin/arguments.h"
#include "gin/converter.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"

namespace extensions {

namespace {

// Firefox's words for Chromium's `error`, or "" where it has none.
std::string FirefoxInvocationError(std::string_view method_name,
                                   std::string_view error,
                                   const gin::Arguments& call) {
  if (error == api_errors::NoMatchingSignature()) {
    return base::StrCat({"Incorrect argument types for ", method_name, "."});
  }
  if (error == api::public_suffix::kInvalidHostname) {
    return base::StrCat({"Invalid hostname: ",
                         gin::V8ToString(call.isolate(), call.GetAll()[0])});
  }
  return std::string();
}

}  // namespace

void ThrowInvocationError(v8::Local<v8::Context> context,
                          std::string_view method_name,
                          std::string_view expected_signature,
                          std::string_view error,
                          gin::Arguments& call) {
  if (firefox_schema_view::IsFirefoxContext(context)) {
    const std::string firefox_error =
        FirefoxInvocationError(method_name, error, call);
    if (!firefox_error.empty()) {
      v8::Isolate* isolate = call.isolate();
      v8::Local<v8::String> message = gin::StringToV8(isolate, firefox_error);
      isolate->ThrowException(v8::Exception::Error(message));
      return;
    }
  }
  call.ThrowTypeError(
      api_errors::InvocationError(method_name, expected_signature, error));
}

}  // namespace extensions
