// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/bindings/firefox_script_arguments.h"

#include <cstdint>

#include "extensions/renderer/bindings/firefox_schema_view.h"
#include "gin/converter.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-json.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"

namespace extensions {

std::string CopyFirefoxScriptArguments(v8::Local<v8::Context> context,
                                       std::string_view method,
                                       v8::LocalVector<v8::Value>& arguments) {
  if (method != "scripting.executeScript" ||
      !firefox_schema_view::IsFirefoxContext(context) || arguments.empty() ||
      !arguments[0]->IsObject()) {
    return std::string();
  }

  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::TryCatch try_catch(isolate);
  v8::Local<v8::Object> injection = arguments[0].As<v8::Object>();
  v8::Local<v8::String> args_key = gin::StringToSymbol(isolate, "args");
  v8::Local<v8::Value> args;
  // The schema refuses `args` that aren't an array itself.
  if (!injection->Get(context, args_key).ToLocal(&args) || !args->IsArray()) {
    return std::string();
  }
  v8::Local<v8::String> json;
  if (!v8::JSON::Stringify(context, args).ToLocal(&json) ||
      !v8::JSON::Parse(context, json).ToLocal(&args)) {
    return "Unserializable arguments";
  }

  // The add-on's own object stays as it is.
  v8::Local<v8::Object> copy = v8::Object::New(isolate);
  v8::Local<v8::Array> keys;
  if (!injection->GetOwnPropertyNames(context).ToLocal(&keys)) {
    return std::string();
  }
  for (uint32_t i = 0; i < keys->Length(); ++i) {
    v8::Local<v8::Value> key;
    v8::Local<v8::Value> value;
    if (!keys->Get(context, i).ToLocal(&key) ||
        !injection->Get(context, key).ToLocal(&value) ||
        copy->Set(context, key, value).IsNothing()) {
      return std::string();
    }
  }
  if (copy->Set(context, args_key, args).IsNothing()) {
    return std::string();
  }
  arguments[0] = copy;
  return std::string();
}

}  // namespace extensions
