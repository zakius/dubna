// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/firefox_user_scripts.h"

#include <string>
#include <tuple>
#include <utility>

#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/firefox_user_scripts.h"
#include "extensions/common/mojom/api_permission_id.mojom-shared.h"
#include "extensions/common/mojom/context_type.mojom.h"
#include "extensions/common/mojom/host_id.mojom.h"
#include "extensions/common/permissions/permissions_data.h"
#include "extensions/common/user_script.h"
#include "extensions/renderer/firefox_add_on_bindings.h"
#include "extensions/renderer/firefox_user_script_membrane.h"
#include "extensions/renderer/renderer_extension_registry.h"
#include "extensions/renderer/script_context.h"
#include "gin/converter.h"
#include "third_party/blink/public/common/tokens/tokens.h"
#include "third_party/blink/public/platform/scheduler/web_agent_group_scheduler.h"
#include "third_party/blink/public/platform/web_string.h"
#include "third_party/blink/public/web/web_frame.h"
#include "third_party/blink/public/web/web_local_frame.h"
#include "url/gurl.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-function-callback.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-microtask-queue.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"

namespace extensions {

namespace {

using CallInfo = v8::FunctionCallbackInfo<v8::Value>;

v8::Local<v8::Private> Key(v8::Isolate* isolate, const char* name) {
  return v8::Private::ForApi(isolate, gin::StringToSymbol(isolate, name));
}

// The onBeforeScript listeners of the content scripts' `context`, a Set that
// its global keeps.
v8::Local<v8::Set> Listeners(v8::Local<v8::Context> context) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Local<v8::Private> key = Key(isolate, "dubnaBeforeUserScript");
  v8::Local<v8::Value> listeners;
  if (context->Global()->GetPrivate(context, key).ToLocal(&listeners) &&
      listeners->IsSet()) {
    return listeners.As<v8::Set>();
  }
  v8::Local<v8::Set> none = v8::Set::New(isolate);
  std::ignore = context->Global()->SetPrivate(context, key, none);
  return none;
}

// Whether this is the first call in the document of `context`.
bool TakeFirstRun(v8::Local<v8::Context> context) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Context::Scope context_scope(context);
  v8::MicrotasksScope microtasks(context,
                                 v8::MicrotasksScope::kDoNotRunMicrotasks);
  v8::Local<v8::Private> key = Key(isolate, "dubnaApiScriptRan");
  v8::Local<v8::Value> ran;
  if (context->Global()->GetPrivate(context, key).ToLocal(&ran) &&
      ran->IsTrue()) {
    return false;
  }
  std::ignore = context->Global()->SetPrivate(context, key, v8::True(isolate));
  return true;
}

void AddListener(const CallInfo& info) {
  v8::Isolate* isolate = info.GetIsolate();
  if (!info[0]->IsFunction()) {
    isolate->ThrowException(v8::Exception::TypeError(gin::StringToV8(
        isolate,
        "Type error for parameter callback (Expected function) for "
        "userScripts.onBeforeScript.")));
    return;
  }
  v8::Local<v8::Context> context = isolate->GetCurrentContext();
  std::ignore = Listeners(context)->Add(context, info[0]);
}

void RemoveListener(const CallInfo& info) {
  v8::Local<v8::Context> context = info.GetIsolate()->GetCurrentContext();
  std::ignore = Listeners(context)->Delete(context, info[0]);
}

void HasListener(const CallInfo& info) {
  v8::Local<v8::Context> context = info.GetIsolate()->GetCurrentContext();
  info.GetReturnValue().Set(
      Listeners(context)->Has(context, info[0]).FromMaybe(false));
}

// Calls the onBeforeScript listeners for the user script of `user_world`.
void DispatchBeforeScript(blink::WebLocalFrame* frame,
                          int32_t api_world,
                          int32_t user_world,
                          std::string_view metadata) {
  v8::Isolate* isolate = frame->GetAgentGroupScheduler()->Isolate();
  v8::HandleScope handle_scope(isolate);
  v8::Local<v8::Context> api =
      frame->GetScriptContextFromWorldId(isolate, api_world);
  v8::Local<v8::Context> user =
      frame->GetScriptContextFromWorldId(isolate, user_world);
  if (api.IsEmpty() || user.IsEmpty()) {
    return;
  }
  v8::Context::Scope context_scope(api);
  v8::MicrotasksScope microtasks(api, v8::MicrotasksScope::kRunMicrotasks);
  v8::Local<v8::Array> listeners = Listeners(api)->AsArray();
  if (listeners->Length() == 0) {
    return;
  }
  v8::Local<v8::Value> script =
      CreateFirefoxUserScriptObject(api, user, metadata);
  for (uint32_t i = 0; i < listeners->Length(); ++i) {
    // The console gets what a listener throws, and the user script still runs,
    // as in Firefox.
    v8::TryCatch try_catch(isolate);
    try_catch.SetVerbose(true);
    v8::Local<v8::Value> listener;
    if (listeners->Get(api, i).ToLocal(&listener)) {
      std::ignore = listener.As<v8::Function>()->Call(
          api, v8::Undefined(isolate), 1, &script);
    }
  }
}

}  // namespace

bool PrepareFirefoxUserScript(blink::WebLocalFrame* frame,
                              const ExtensionId& extension_id,
                              int32_t api_world,
                              int32_t user_world,
                              std::vector<blink::WebScriptSource>& sources) {
  // The order of the sources is in extensions/common/firefox_user_scripts.h.
  const Extension* extension =
      RendererExtensionRegistry::Get()->GetByID(extension_id);
  const bool has_api_script =
      extension && sources.size() > 1 &&
      GURL(sources[1].url) == FirefoxUserScriptsApiScript(*extension);
  std::vector<blink::WebScriptSource> own;
  for (size_t i = has_api_script ? 2 : 1; i < sources.size(); ++i) {
    own.push_back(std::move(sources[i]));
  }
  const std::string metadata = sources[0].code.Utf8();
  std::vector<blink::WebScriptSource> prelude =
      std::exchange(sources, std::move(own));
  if (!has_api_script) {
    return true;
  }

  // Any of the add-on's code may remove the frame.
  const blink::LocalFrameToken token = frame->GetLocalFrameToken();
  v8::Isolate* isolate = frame->GetAgentGroupScheduler()->Isolate();
  v8::HandleScope handle_scope(isolate);
  v8::Local<v8::Context> api =
      frame->GetScriptContextFromWorldId(isolate, api_world);
  if (api.IsEmpty()) {
    return false;
  }
  if (TakeFirstRun(api)) {
    frame->ExecuteScriptInIsolatedWorld(
        api_world, prelude[1], blink::BackForwardCacheAware::kPossiblyDisallow);
    if (!blink::WebLocalFrame::FromFrameToken(token)) {
      return false;
    }
  }
  DispatchBeforeScript(frame, api_world, user_world, metadata);
  return blink::WebLocalFrame::FromFrameToken(token) != nullptr;
}

void SeparateFirefoxUserScripts(ScriptContext* script_context) {
  const Extension* extension = script_context->extension();
  if (!extension || !IsFirefoxAddOn(*extension)) {
    return;
  }
  if (script_context->context_type() == mojom::ContextType::kUserScript ||
      (script_context->context_type() == mojom::ContextType::kContentScript &&
       extension->manifest_version() == 2 &&
       extension->manifest()->FindKey("user_scripts"))) {
    script_context->v8_context()->UseDefaultSecurityToken();
  }
}

void AddFirefoxUserScriptsEvent(ScriptContext* script_context) {
  const Extension* extension = script_context->extension();
  if (script_context->context_type() != mojom::ContextType::kContentScript ||
      !extension || FirefoxUserScriptsApiScript(*extension).is_empty()) {
    return;
  }
  v8::Isolate* isolate = script_context->isolate();
  v8::Local<v8::Context> context = script_context->v8_context();
  v8::Context::Scope context_scope(context);
  v8::MicrotasksScope microtasks(context,
                                 v8::MicrotasksScope::kDoNotRunMicrotasks);
  v8::Local<v8::Object> event = v8::Object::New(isolate);
  constexpr struct {
    const char* name;
    v8::FunctionCallback callback;
  } kMethods[] = {
      {"addListener", &AddListener},
      {"removeListener", &RemoveListener},
      {"hasListener", &HasListener},
  };
  for (const auto& method : kMethods) {
    v8::Local<v8::Function> function;
    if (v8::Function::New(context, method.callback, v8::Local<v8::Value>(), 1,
                          v8::ConstructorBehavior::kThrow)
            .ToLocal(&function)) {
      std::ignore = event->CreateDataProperty(
          context, gin::StringToSymbol(isolate, method.name), function);
    }
  }
  v8::Local<v8::Object> user_scripts = v8::Object::New(isolate);
  std::ignore = user_scripts->CreateDataProperty(
      context, gin::StringToSymbol(isolate, "onBeforeScript"), event);
  AddFirefoxContentScriptApi(context, "userScripts", user_scripts);
}

bool IsFirefoxUserScriptContext(const ScriptContext& script_context) {
  const Extension* extension = script_context.extension();
  // Manifest V3's user scripts are Chromium's.
  return script_context.context_type() == mojom::ContextType::kUserScript &&
         extension && extension->manifest_version() == 2 &&
         IsFirefoxAddOn(*extension);
}

bool IsFirefoxUserScriptWithoutApi(ScriptContext& script_context) {
  if (IsFirefoxUserScriptContext(script_context)) {
    return true;
  }
  const Extension* extension = script_context.extension();
  return script_context.context_type() == mojom::ContextType::kUserScript &&
         extension && IsFirefoxAddOn(*extension) &&
         !script_context.GetAvailability("runtime.sendMessage").is_available();
}

bool LostFirefoxUserScriptsPermission(const UserScript& script) {
  if (script.GetSource() != UserScript::Source::kDynamicUserScript ||
      script.host_id().type != mojom::HostID::HostType::kExtensions) {
    return false;
  }
  const Extension* extension =
      RendererExtensionRegistry::Get()->GetByID(script.host_id().id);
  return extension && IsFirefoxAddOn(*extension) &&
         !extension->permissions_data()->HasAPIPermission(
             mojom::APIPermissionID::kUserScripts);
}

std::string_view FirefoxApiProperty(std::string_view api_name) {
  return api_name == kFirefoxUserScriptsApi ? "userScripts" : api_name;
}

}  // namespace extensions
