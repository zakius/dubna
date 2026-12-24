// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/firefox_last_error.h"

#include <tuple>

#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/renderer/bindings/firefox_schema_view.h"
#include "extensions/renderer/script_context.h"
#include "gin/converter.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-microtask-queue.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"

namespace extensions {

void AddFirefoxNullLastError(ScriptContext* script_context,
                             std::string_view api_name,
                             v8::Local<v8::Object> binding) {
  const Extension* extension = script_context->extension();
  // Manifest V3 has no extension.lastError.
  if (!extension || !IsFirefoxAddOn(*extension) ||
      (api_name != "runtime" &&
       (api_name != "extension" || extension->manifest_version() >= 3))) {
    return;
  }
  v8::Isolate* isolate = script_context->isolate();
  v8::Local<v8::Name> names[] = {gin::StringToSymbol(isolate, "lastError")};
  v8::Local<v8::Value> values[] = {v8::Null(isolate)};
  v8::Local<v8::Object> holder =
      v8::Object::New(isolate, binding->GetPrototype(), names, values, 1);
  std::ignore = binding->SetPrototype(script_context->v8_context(), holder);
}

void MakeFirefoxLastErrorAnError(v8::Local<v8::Context> context,
                                 v8::Local<v8::Object> last_error) {
  if (!firefox_schema_view::IsFirefoxContext(context)) {
    return;
  }
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Context::Scope context_scope(context);
  // V8 wants a scope for a call that could run script.
  v8::MicrotasksScope microtasks(isolate, context->GetMicrotaskQueue(),
                                 v8::MicrotasksScope::kDoNotRunMicrotasks);
  // A new error has the context's own Error.prototype, also where the page has
  // replaced window.Error.
  v8::Local<v8::String> no_message = v8::String::Empty(isolate);
  v8::Local<v8::Value> error = v8::Exception::Error(no_message);
  std::ignore =
      last_error->SetPrototype(context, error.As<v8::Object>()->GetPrototype());
}

}  // namespace extensions
