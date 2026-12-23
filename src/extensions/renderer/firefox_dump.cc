// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/firefox_dump.h"

#include <tuple>

#include "base/logging.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/renderer/firefox_worker.h"
#include "extensions/renderer/script_context.h"
#include "gin/converter.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-function-callback.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"

namespace extensions {

namespace {

void Dump(const v8::FunctionCallbackInfo<v8::Value>& info) {
  v8::Isolate* isolate = info.GetIsolate();
  v8::Local<v8::String> message;
  // The conversion runs with the log off too: in Firefox it calls the value's
  // toString(), and throws for a symbol, whatever the pref says.
  if (info.Length() < 1 ||
      !info[0]->ToString(isolate->GetCurrentContext()).ToLocal(&message)) {
    return;
  }
  VLOG(1) << gin::V8ToString(isolate, message);
}

// The property is one that a script's own `var`, `let` or `function dump` can
// replace.
void SetDump(v8::Local<v8::Context> context) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Local<v8::Function> function;
  if (!v8::Function::New(context, &Dump, v8::Local<v8::Value>(), 1,
                         v8::ConstructorBehavior::kThrow)
           .ToLocal(&function)) {
    return;
  }
  v8::Local<v8::String> name = gin::StringToSymbol(isolate, "dump");
  function->SetName(name);
  std::ignore = context->Global()->CreateDataProperty(context, name, function);
}

}  // namespace

void AddFirefoxDump(ScriptContext* script_context) {
  const Extension* extension = script_context->extension();
  if (!extension || !IsFirefoxAddOn(*extension)) {
    return;
  }
  v8::Local<v8::Context> context = script_context->v8_context();
  v8::Context::Scope context_scope(context);
  SetDump(context);
}

void AddFirefoxWorkerDump(v8::Local<v8::Context> context) {
  if (IsFirefoxAddOnWorker(context)) {
    v8::Context::Scope context_scope(context);
    SetDump(context);
  }
}

}  // namespace extensions
