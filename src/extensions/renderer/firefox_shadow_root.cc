// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/firefox_shadow_root.h"

#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/renderer/firefox_user_scripts.h"
#include "extensions/renderer/script_context.h"
#include "gin/converter.h"
#include "third_party/blink/public/web/web_element.h"
#include "third_party/blink/public/web/web_node.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-function-callback.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-microtask-queue.h"
#include "v8/include/v8-object.h"

namespace extensions {

namespace {

void GetShadowRoot(const v8::FunctionCallbackInfo<v8::Value>& info) {
  v8::Isolate* isolate = info.GetIsolate();
  blink::WebElement element =
      blink::WebElement::FromV8Value(isolate, info.This());
  if (element.IsNull()) {
    isolate->ThrowException(v8::Exception::TypeError(
        gin::StringToV8(isolate, "Illegal invocation")));
    return;
  }
  blink::WebNode shadow_root = element.OpenOrClosedShadowRoot();
  if (shadow_root.IsNull()) {
    info.GetReturnValue().SetNull();
  } else {
    info.GetReturnValue().Set(shadow_root.ToV8Value(isolate));
  }
}

}  // namespace

void AddFirefoxShadowRoot(ScriptContext* script_context) {
  const Extension* extension = script_context->extension();
  if (!extension || !IsFirefoxAddOn(*extension) ||
      IsFirefoxUserScriptContext(*script_context)) {
    return;
  }
  v8::Isolate* isolate = script_context->isolate();
  v8::Local<v8::Context> context = script_context->v8_context();
  v8::Context::Scope context_scope(context);
  v8::MicrotasksScope microtasks_scope(
      context, v8::MicrotasksScope::kDoNotRunMicrotasks);
  v8::Local<v8::Value> element;
  v8::Local<v8::Value> prototype;
  v8::Local<v8::Function> getter;
  // No script has run in `context` yet.
  if (!context->Global()
           ->Get(context, gin::StringToSymbol(isolate, "Element"))
           .ToLocal(&element) ||
      !element->IsObject() ||
      !element.As<v8::Object>()
           ->Get(context, gin::StringToSymbol(isolate, "prototype"))
           .ToLocal(&prototype) ||
      !prototype->IsObject() ||
      !v8::Function::New(context, &GetShadowRoot, v8::Local<v8::Value>(), 0,
                         v8::ConstructorBehavior::kThrow,
                         v8::SideEffectType::kHasNoSideEffect)
           .ToLocal(&getter)) {
    return;
  }
  prototype.As<v8::Object>()->SetAccessorProperty(
      gin::StringToSymbol(isolate, "openOrClosedShadowRoot"), getter);
}

}  // namespace extensions
