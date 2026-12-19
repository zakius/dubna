// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/api/messaging/firefox_port_error.h"

#include <tuple>

#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/renderer/script_context.h"
#include "gin/converter.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"

namespace extensions {

namespace {

// Reasons that only Chromium calls errors: in Firefox a native application's
// exit and the other page's leaving are normal ends, with a null error. They
// are the browser's kNativeHostExited (native_message_host.cc) and
// kClosedWhenPageEntersBFCache (extension_message_port.cc), which the renderer
// can't include.
constexpr std::string_view kNativeHostExited = "Native host has exited.";
constexpr std::string_view kClosedWhenPageEntersBFCache =
    "The page keeping the extension port is moved into back/forward cache, so "
    "the message channel is closed.";

}  // namespace

void SetFirefoxPortError(ScriptContext* script_context,
                         v8::Local<v8::Object> port,
                         std::string_view error) {
  const Extension* extension = script_context->extension();
  if (!extension || !IsFirefoxAddOn(*extension)) {
    return;
  }
  v8::Isolate* isolate = script_context->isolate();
  v8::Local<v8::Value> value = v8::Null(isolate);
  if (!error.empty() && error != kNativeHostExited &&
      error != kClosedWhenPageEntersBFCache) {
    value = v8::Exception::Error(gin::StringToV8(isolate, error));
  }
  std::ignore = port->CreateDataProperty(
      script_context->v8_context(), gin::StringToSymbol(isolate, "error"),
      value);
}

}  // namespace extensions
