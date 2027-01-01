// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/firefox_navigator.h"

#include <string_view>
#include <tuple>

#include "base/memory/scoped_refptr.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/firefox_host_permissions.h"
#include "extensions/common/firefox_user_agent.h"
#include "extensions/common/mojom/context_type.mojom.h"
#include "extensions/renderer/firefox_worker.h"
#include "extensions/renderer/script_context.h"
#include "gin/converter.h"
#include "third_party/blink/public/platform/web_string.h"
#include "third_party/blink/public/web/web_firefox_content_object.h"
#include "third_party/blink/public/web/web_firefox_url.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-function-callback.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-microtask-queue.h"
#include "v8/include/v8-object.h"

namespace extensions {

namespace {

void GetData(const v8::FunctionCallbackInfo<v8::Value>& info) {
  info.GetReturnValue().Set(info.DataV2().As<v8::Value>());
}

void SetGetter(v8::Local<v8::Context> context,
               v8::Local<v8::Object> object,
               std::string_view name,
               std::string_view value) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Local<v8::Function> getter;
  if (v8::Function::New(context, &GetData, gin::StringToV8(isolate, value), 0,
                        v8::ConstructorBehavior::kThrow,
                        v8::SideEffectType::kHasNoSideEffect)
          .ToLocal(&getter)) {
    object->SetAccessorProperty(gin::StringToSymbol(isolate, name), getter);
  }
}

// Changes navigator's prototype, where Chromium has these properties too. No
// script has run in `context` yet.
void SetNavigator(v8::Local<v8::Context> context) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Context::Scope context_scope(context);
  v8::MicrotasksScope microtasks_scope(
      context, v8::MicrotasksScope::kDoNotRunMicrotasks);
  v8::Local<v8::Value> navigator;
  if (!context->Global()
           ->Get(context, gin::StringToSymbol(isolate, "navigator"))
           .ToLocal(&navigator) ||
      !navigator->IsObject()) {
    return;
  }
  v8::Local<v8::Object> prototype =
      navigator.As<v8::Object>()->GetPrototype().As<v8::Object>();
  SetGetter(context, prototype, "userAgent", FirefoxUserAgent());
  SetGetter(context, prototype, "appVersion", kFirefoxNavigatorAppVersion);
  std::ignore =
      prototype->Delete(context, gin::StringToSymbol(isolate, "userAgentData"));
  // Both browsers have the rest in pages alone, not in workers.
  if (!prototype->Has(context, gin::StringToSymbol(isolate, "vendor"))
           .FromMaybe(false)) {
    return;
  }
  SetGetter(context, prototype, "vendor", "");
  SetGetter(context, prototype, "productSub", "20100101");
  SetGetter(context, prototype, "oscpu", kFirefoxNavigatorOscpu);
  // The fixed date that Firefox gives pages in place of its own build's.
  SetGetter(context, prototype, "buildID", "20181001000000");
}

}  // namespace

void SetFirefoxNavigator(const ScriptContext& script_context) {
  const Extension* owner = script_context.extension();
  if (!owner && script_context.context_type() != mojom::ContextType::kContentScript &&
      script_context.context_type() != mojom::ContextType::kUserScript) {
    owner = script_context.effective_extension();
  }
  if (owner && IsFirefoxAddOn(*owner)) {
    blink::SetFirefoxURLContext(script_context.v8_context(),
                                blink::WebString::FromUtf8(owner->id()));
  }
  // Firefox gives `content` to Manifest V2 alone. In Manifest V3 a content
  // script's own fetch() makes the page's requests.
  if (owner && IsFirefoxAddOn(*owner) && owner->manifest_version() == 2 &&
      script_context.context_type() == mojom::ContextType::kContentScript) {
    blink::AddFirefoxContentObject(script_context.v8_context());
  }
  // A content script or user script shares its page's navigator, as in Firefox.
  if (script_context.context_type() == mojom::ContextType::kContentScript ||
      script_context.context_type() == mojom::ContextType::kUserScript) {
    return;
  }
  // The effective extension is also that of the add-on's about:blank frames,
  // and of a frame before its page loads, whose navigator the page can keep.
  const Extension* extension = script_context.effective_extension();
  if (extension && IsFirefoxAddOn(*extension)) {
    SetNavigator(script_context.v8_context());
  }
}

void RegisterFirefoxAddOn(const Extension& extension) {
  if (IsFirefoxAddOn(extension)) {
    blink::AddFirefoxAddOn(blink::WebString::FromUtf8(extension.id()),
                           ContentScriptsLoadOwnFiles(extension));
  }
}

void SetFirefoxWorkerNavigator(v8::Local<v8::Context> context) {
  scoped_refptr<const Extension> extension = FirefoxAddOnOfWorker(context);
  if (extension) {
    blink::SetFirefoxURLContext(context,
                                blink::WebString::FromUtf8(extension->id()));
    SetNavigator(context);
  }
}

}  // namespace extensions
