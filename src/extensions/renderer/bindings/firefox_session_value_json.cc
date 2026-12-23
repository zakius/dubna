// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/bindings/firefox_session_value_json.h"

#include "extensions/renderer/bindings/firefox_schema_view.h"
#include "gin/converter.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-json.h"
#include "v8/include/v8-message.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-value.h"

namespace extensions {

std::string StringifyFirefoxSessionValue(
    v8::Local<v8::Context> context,
    std::string_view method,
    v8::LocalVector<v8::Value>& arguments) {
  // The schema refuses a call without a value itself.
  if ((method != "sessions.setTabValue" &&
       method != "sessions.setWindowValue") ||
      !firefox_schema_view::IsFirefoxContext(context) || arguments.size() < 3 ||
      arguments[2]->IsUndefined()) {
    return std::string();
  }

  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::TryCatch try_catch(isolate);
  v8::Local<v8::String> json;
  if (!v8::JSON::Stringify(context, arguments[2]).ToLocal(&json)) {
    return gin::V8ToString(isolate, try_catch.Message()->Get());
  }
  // V8 writes a value that JSON has no text for, such as a function, as
  // "undefined".
  if (gin::V8ToString(isolate, json) == "undefined") {
    json = gin::StringToV8(isolate, "null");
  }
  arguments[2] = json;
  return std::string();
}

}  // namespace extensions
