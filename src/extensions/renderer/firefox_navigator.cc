// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/firefox_navigator.h"

#include <algorithm>
#include <array>
#include <string_view>
#include <tuple>

#include "base/memory/scoped_refptr.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/firefox_gecko_id.h"
#include "extensions/common/firefox_user_agent.h"
#include "extensions/common/manifest.h"
#include "extensions/common/mojom/context_type.mojom.h"
#include "extensions/renderer/firefox_worker.h"
#include "extensions/renderer/script_context.h"
#include "gin/converter.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-function-callback.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-microtask-queue.h"
#include "v8/include/v8-object.h"

namespace extensions {

namespace {

// The Gecko IDs of the add-ons whose pages and workers keep Chromium's
// navigator. They tell Firefox by moz-extension: in their address, which no
// page has here, and then read Chromium's version from the user agent. Without
// it they take the browser for version 120, and inject their scripts as Firefox
// before 128 needed it, with wrappedJSObject (dubna#100). All are uBlock Origin
// or made from it.
constexpr auto kChromiumNavigator = std::to_array<std::string_view>({
    "uBlock0@raymondhill.net",
    "adnauseam@rednoise.org",
    "AdBlockerLavaSoftFF@lavasoft.com",
    "bidev@ingenit.com",
});

// Whether `extension`, a Firefox add-on, gets Firefox's navigator.
bool HasFirefoxNavigator(const Extension& extension) {
  return !std::ranges::contains(kChromiumNavigator,
                                GeckoId(*extension.manifest()->value()));
}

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
  // A content script or user script shares its page's navigator, as in Firefox.
  if (script_context.context_type() == mojom::ContextType::kContentScript ||
      script_context.context_type() == mojom::ContextType::kUserScript) {
    return;
  }
  // The effective extension is also that of the add-on's about:blank frames,
  // and of a frame before its page loads, whose navigator the page can keep.
  const Extension* extension = script_context.effective_extension();
  if (extension && IsFirefoxAddOn(*extension) &&
      HasFirefoxNavigator(*extension)) {
    SetNavigator(script_context.v8_context());
  }
}

void SetFirefoxWorkerNavigator(v8::Local<v8::Context> context) {
  scoped_refptr<const Extension> extension = FirefoxAddOnOfWorker(context);
  if (extension && HasFirefoxNavigator(*extension)) {
    SetNavigator(context);
  }
}

}  // namespace extensions
