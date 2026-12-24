// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/bindings/firefox_send_message.h"

#include "extensions/common/mojom/context_type.mojom-shared.h"
#include "extensions/renderer/bindings/firefox_schema_view.h"
#include "extensions/renderer/get_script_context.h"
#include "extensions/renderer/script_context.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"

namespace extensions {

namespace {

// sendMessage() has no options any more, so Firefox takes only empty ones.
bool CanBeOptions(v8::Local<v8::Context> context, v8::Local<v8::Value> value) {
  if (value->IsNullOrUndefined()) {
    return true;
  }
  if (!value->IsObject() || value->IsFunction()) {
    return false;
  }
  v8::TryCatch try_catch(v8::Isolate::GetCurrent());
  v8::Local<v8::Array> keys;
  return value.As<v8::Object>()->GetOwnPropertyNames(context).ToLocal(&keys) &&
         keys->Length() == 0;
}

}  // namespace

// Firefox's parseBonkersArgs() (child/ext-runtime.js).
std::string TakeFirefoxSendMessageArguments(
    v8::Local<v8::Context> context,
    std::string_view method,
    v8::LocalVector<v8::Value>& arguments) {
  if (method != "runtime.sendMessage" ||
      !firefox_schema_view::IsFirefoxContext(context)) {
    return std::string();
  }

  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Local<v8::Value> null = v8::Null(isolate);
  size_t size = arguments.size();
  v8::Local<v8::Value> callback = null;
  if (size > 0 && arguments[size - 1]->IsFunction()) {
    callback = arguments[size - 1];
    --size;
  }

  if (size == 0) {
    // In a user script the call throws, as Chromium's does without arguments.
    if (const ScriptContext* script_context =
            GetScriptContextFromV8Context(context);
        script_context &&
        script_context->context_type() == mojom::ContextType::kUserScript) {
      return std::string();
    }
    return "runtime.sendMessage's message argument is missing";
  }
  if (size == 1 || (size == 2 && CanBeOptions(context, arguments[1]))) {
    arguments = {null, arguments[0], null, callback};
    return std::string();
  }
  if (size > 2 && !CanBeOptions(context, arguments[2])) {
    return "runtime.sendMessage's options argument is invalid";
  }
  if (size == 4 && callback->IsNull() && arguments[3]->BooleanValue(isolate)) {
    return "runtime.sendMessage's last argument is not a function";
  }
  if (size > 4 || (size == 4 && !arguments[3]->IsNullOrUndefined())) {
    return "runtime.sendMessage received too many arguments";
  }
  v8::Local<v8::Value> extension_id = arguments[0];
  if (!extension_id->BooleanValue(isolate)) {
    extension_id = null;
  } else if (!extension_id->IsString()) {
    return "runtime.sendMessage's extensionId argument is invalid";
  }
  arguments = {extension_id, arguments[1], null, callback};
  return std::string();
}

std::string FirefoxCloneError(v8::Local<v8::Context> context,
                              std::string_view error) {
  // kErrorCouldNotSerialize of messaging_util.cc.
  if (error != "Could not serialize message." ||
      !firefox_schema_view::IsFirefoxContext(context)) {
    return std::string();
  }
  return "The object could not be cloned.";
}

}  // namespace extensions
