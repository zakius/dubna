// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/firefox_browser_object.h"

#include <algorithm>
#include <array>
#include <iterator>
#include <string_view>
#include <tuple>

#include "extensions/common/extension.h"
#include "extensions/common/extension_api.h"
#include "extensions/common/features/feature.h"
#include "extensions/common/features/feature_provider.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/firefox_gecko_id.h"
#include "extensions/common/manifest.h"
#include "extensions/common/mojom/context_type.mojom.h"
#include "extensions/renderer/firefox_members.h"
#include "extensions/renderer/firefox_menu_target_element.h"
#include "extensions/renderer/module_system.h"
#include "extensions/renderer/script_context.h"
#include "gin/converter.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-function-callback.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-microtask-queue.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-script.h"

namespace extensions {

namespace {

// On a marked browser object: true.
constexpr char kMarkKey[] = "firefox_browser_object";
// On chrome's object of an API: browser's object of it.
constexpr char kBrowserApiKey[] = "firefox_browser_api";

// The Gecko IDs of the add-ons whose content scripts tell Firefox from Chrome
// by window.chrome.
constexpr auto kNeedsNoWindowChrome = std::to_array<std::string_view>({
    // GNOME Shell integration: it gives extensions.gnome.org its
    // chrome.runtime.sendMessage() only without a window.chrome.
    "chrome-gnome-shell@gnome.org",
});

v8::Local<v8::Private> GetKey(const char* name) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  return v8::Private::ForApi(isolate, gin::StringToSymbol(isolate, name));
}

// Reads the property from chrome's object of the API, info's data.
void ReadChromeProperty(v8::Local<v8::Name> name,
                        const v8::PropertyCallbackInfo<v8::Value>& info) {
  v8::Local<v8::Object> chrome_api =
      info.DataV2().As<v8::Value>().As<v8::Object>();
  v8::Local<v8::Context> context =
      chrome_api->GetCreationContextChecked(info.GetIsolate());
  v8::Local<v8::Value> value;
  if (chrome_api->Get(context, name).ToLocal(&value)) {
    info.GetReturnValue().Set(value);
  }
}

}  // namespace

bool ShareFirefoxBrowserObject(const ScriptContext& script_context,
                               v8::Local<v8::Object> chrome) {
  const Extension* extension = script_context.extension();
  if (!extension || !IsFirefoxAddOn(*extension) ||
      (script_context.context_type() != mojom::ContextType::kContentScript &&
       (script_context.context_type() !=
            mojom::ContextType::kPrivilegedExtension ||
        extension->manifest_version() < 3))) {
    return false;
  }
  v8::Local<v8::Context> context = script_context.v8_context();
  v8::Local<v8::String> name =
      gin::StringToSymbol(script_context.isolate(), "browser");
  if (!context->Global()->HasOwnProperty(context, name).FromMaybe(true)) {
    std::ignore = context->Global()->CreateDataProperty(context, name, chrome);
  }
  return true;
}

void MarkFirefoxBrowserObject(const ScriptContext& script_context,
                              v8::Local<v8::Object> chrome,
                              v8::Local<v8::Object> browser) {
  const Extension* extension = script_context.extension();
  if (!extension || !IsFirefoxAddOn(*extension) ||
      extension->manifest_version() != 2 ||
      script_context.context_type() !=
          mojom::ContextType::kPrivilegedExtension ||
      browser == chrome) {
    return;
  }
  std::ignore =
      browser->SetPrivate(script_context.v8_context(), GetKey(kMarkKey),
                          v8::True(script_context.isolate()));
}

bool IsFirefoxBrowserObject(v8::Local<v8::Context> context,
                            v8::Local<v8::Object> object) {
  return object->HasPrivate(context, GetKey(kMarkKey)).FromMaybe(false);
}

v8::Local<v8::Object> GetFirefoxBrowserApi(
    ScriptContext& script_context,
    const std::string& api_name,
    v8::Local<v8::Object> chrome_api,
    base::FunctionRef<v8::Local<v8::Object>(const std::string&)> create_api) {
  v8::Local<v8::Context> context = script_context.v8_context();
  // browser.menus finds browser.contextMenus' object here: chrome has one
  // object under both names.
  v8::Local<v8::Object> browser_api =
      FindFirefoxBrowserApi(context, chrome_api);
  if (!browser_api.IsEmpty()) {
    return browser_api;
  }

  const Feature* feature = FeatureProvider::GetAPIFeature(api_name);
  const std::string source(
      feature && !feature->source().empty() ? feature->source() : api_name);
  // A namespace without a schema of its own only holds others, such as
  // Chromium's system.cpu. Firefox has none of them.
  if (!ExtensionAPI::GetSharedInstance()->GetSchema(source)) {
    return chrome_api;
  }

  browser_api = create_api(source);
  DeleteChromiumProperties(script_context, source, browser_api);
  AddFirefoxGetTargetElement(&script_context, source, browser_api);
  if (source == "runtime" || source == "extension") {
    std::ignore = browser_api->SetNativeDataProperty(
        context, gin::StringToSymbol(script_context.isolate(), "lastError"),
        &ReadChromeProperty, /*setter=*/nullptr, chrome_api);
  }
  // The custom bindings work by an API's name, whichever object a call came
  // through. proxy's set functions on the object too
  // (proxy_custom_bindings.js).
  if (source == "proxy") {
    v8::Local<v8::Value> args[] = {browser_api};
    script_context.module_system()->CallModuleMethodSafe(
        source, "setUpBrowserProxy", std::size(args), args);
  }
  std::ignore =
      chrome_api->SetPrivate(context, GetKey(kBrowserApiKey), browser_api);
  return browser_api;
}

v8::Local<v8::Object> FindFirefoxBrowserApi(v8::Local<v8::Context> context,
                                            v8::Local<v8::Object> chrome_api) {
  v8::Local<v8::Value> browser_api;
  if (!chrome_api->GetPrivate(context, GetKey(kBrowserApiKey))
           .ToLocal(&browser_api) ||
      !browser_api->IsObject()) {
    return v8::Local<v8::Object>();
  }
  return browser_api.As<v8::Object>();
}

void HideFirefoxWindowChrome(const ScriptContext& script_context) {
  const Extension* extension = script_context.extension();
  if (!extension || !IsFirefoxAddOn(*extension) ||
      script_context.context_type() != mojom::ContextType::kContentScript ||
      !std::ranges::contains(kNeedsNoWindowChrome,
                             GeckoId(*extension->manifest()->value()))) {
    return;
  }
  v8::Isolate* isolate = script_context.isolate();
  v8::Local<v8::Context> context = script_context.v8_context();
  v8::Context::Scope scope(context);
  v8::MicrotasksScope microtasks(context,
                                 v8::MicrotasksScope::kDoNotRunMicrotasks);
  // A second run, when the add-on's permissions change, throws: the constants
  // are there.
  v8::TryCatch try_catch(isolate);
  v8::Local<v8::Script> script;
  if (v8::Script::Compile(
          context,
          gin::StringToV8(isolate,
                          "const chrome = globalThis.chrome, browser = chrome;"))
          .ToLocal(&script)) {
    std::ignore = script->Run(context);
  }
  for (const char* name : {"chrome", "browser"}) {
    std::ignore = context->Global()->Delete(
        context, gin::StringToSymbol(isolate, name));
  }
}

}  // namespace extensions
