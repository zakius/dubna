// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/firefox_page_objects.h"

#include <map>
#include <optional>
#include <string>
#include <tuple>

#include "base/check.h"
#include "base/no_destructor.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/mojom/context_type.mojom.h"
#include "extensions/renderer/bindings/firefox_storage_clone.h"
#include "extensions/renderer/firefox_membrane.h"
#include "extensions/renderer/firefox_user_script_membrane.h"
#include "extensions/renderer/firefox_user_scripts.h"
#include "extensions/renderer/get_script_context.h"
#include "extensions/renderer/script_context.h"
#include "gin/converter.h"
#include "third_party/blink/public/web/web_blob.h"
#include "third_party/blink/public/web/web_firefox_page_objects.h"
#include "third_party/blink/public/web/web_local_frame.h"
#include "v8/include/v8-array-buffer.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-function-callback.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-microtask-queue.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-promise.h"
#include "v8/include/v8-proxy.h"
#include "v8/include/v8-script.h"
#include "v8/include/v8-typed-array.h"
#include "v8/include/v8-value.h"

namespace extensions {

namespace {

using firefox_membrane::AddPaired;
using firefox_membrane::CallInfo;
using firefox_membrane::GetPaired;
using firefox_membrane::GetPrivateObject;
using firefox_membrane::IsAlive;
using firefox_membrane::kLinkKey;
using firefox_membrane::Link;
using firefox_membrane::LinkValue;
using firefox_membrane::NewArrayLike;
using firefox_membrane::NewFunction;
using firefox_membrane::ReadLink;
using firefox_membrane::SetPrivateObject;
using firefox_membrane::ThrowError;
using firefox_membrane::Try;
using firefox_membrane::View;
using firefox_membrane::Worlds;

// How deep cloneInto() goes.
constexpr int kCloneLevels = 500;

// The private keys (firefox_membrane.h).
//
// On the content script's global: the link to its page.
constexpr char kPageKey[] = "dubnaPage";
// On an object of the content script: what the page has in its place.
constexpr char kStandInKey[] = "dubnaPageStandIn";
// On a DOM object of the content script that it got for one of the page: that
// one. The page gets it back whatever it is, as it had it already.
constexpr char kPageDOMObjectKey[] = "dubnaPageDOMObject";

// In the link of an exported function, after what LinkValue() puts there:
// allowCrossOriginArguments.
constexpr uint32_t kAllowCrossOrigin = 4;

// The interfaces that have `wrappedJSObject`, for themselves, their objects and
// the interfaces below them. Each costs every content script some time at its
// start, so here are those that add-ons unwrap.
constexpr const char* kUnwrappableInterfaces[] = {
    "EventTarget",  "Event",     "StyleSheet", "CSSRule", "CSSStyleDeclaration",
    "DataTransfer", "Navigator", "Location",   "History", "Storage",
    "Crypto",
};

// Two worlds on one page, as those of two add-ons or of an add-on's content
// scripts and a user script, keep their objects apart: each has its own keys.
struct PageRules : public firefox_membrane::Rules {
  // On an object of the page that stands for the content script's: the
  // original.
  std::string original_key;
};

// ---- From the content script to the page.

// The page's object that the content script's `object` is a view of, or the DOM
// object that it has for, or an empty handle.
v8::Local<v8::Object> ViewedObject(const Worlds& worlds,
                                   v8::Local<v8::Object> object) {
  v8::Local<v8::Object> link_value =
      GetPrivateObject(worlds.viewer, object, kLinkKey);
  if (link_value.IsEmpty()) {
    return GetPaired(worlds, worlds.viewer, object, kPageDOMObjectKey);
  }
  // The content scripts' world may also have views of a user script's objects.
  // The page doesn't get these.
  Link link = ReadLink(link_value);
  return link.worlds.rules == worlds.rules ? link.original
                                           : v8::Local<v8::Object>();
}

// Any access to an opaque object. V8 runs this in the page's world, as `this`
// function is the page's.
void DenyProperty(const CallInfo& info) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  std::string message = "Permission denied to access property";
  if (info.Length() > 1 && info[1]->IsString()) {
    message =
        base::StrCat({message, " \"", gin::V8ToString(isolate, info[1]), "\""});
  }
  ThrowError(isolate->GetCurrentContext(), message);
}

void DenyObject(const CallInfo& info) {
  ThrowError(v8::Isolate::GetCurrent()->GetCurrentContext(),
             "Permission denied to access object");
}

void NoPrototype(const CallInfo& info) {
  info.GetReturnValue().SetNull();
}

void Refuse(const CallInfo& info) {
  info.GetReturnValue().Set(false);
}

// The page's object that gives nothing of the content script's `object` away
// but whether it is a function.
v8::Local<v8::Object> NewOpaque(const Worlds& worlds,
                                v8::Local<v8::Object> object) {
  constexpr struct {
    const char* name;
    v8::FunctionCallback callback;
  } kTraps[] = {
      {"get", &DenyProperty},
      {"set", &DenyProperty},
      {"has", &DenyProperty},
      {"deleteProperty", &DenyProperty},
      {"defineProperty", &DenyProperty},
      {"getOwnPropertyDescriptor", &DenyProperty},
      {"ownKeys", &DenyObject},
      {"apply", &DenyObject},
      {"construct", &DenyObject},
      {"getPrototypeOf", &NoPrototype},
      {"setPrototypeOf", &DenyObject},
      {"preventExtensions", &Refuse},
  };
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Local<v8::Context> page = worlds.viewed;
  v8::Context::Scope scope(page);
  v8::Local<v8::Object> traps =
      v8::Object::New(isolate, v8::Null(isolate), nullptr, nullptr, 0);
  for (const auto& trap : kTraps) {
    std::ignore = traps->CreateDataProperty(
        page, gin::StringToSymbol(isolate, trap.name),
        NewFunction(page, trap.callback, v8::Undefined(isolate)));
  }
  v8::Local<v8::Object> target;
  if (object->IsFunction()) {
    target =
        NewFunction(page, &DenyObject, v8::Undefined(isolate),
                    object->IsConstructor() ? v8::ConstructorBehavior::kAllow
                                            : v8::ConstructorBehavior::kThrow);
  } else {
    target = v8::Object::New(isolate);
  }
  return v8::Proxy::New(page, target, traps).ToLocalChecked();
}

v8::Local<v8::Value> ToPage(const Worlds& worlds, v8::Local<v8::Value> value);

// What the page gets when the content script throws `error`, or its promise
// rejects with it: a primitive or the page's own error, else Firefox's general
// one, with the content script's in the console.
v8::Local<v8::Value> ErrorToPage(const Worlds& worlds,
                                 v8::Local<v8::Value> error) {
  if (!error->IsObject()) {
    return error;
  }
  if (v8::Local<v8::Object> original =
          ViewedObject(worlds, error.As<v8::Object>());
      !original.IsEmpty()) {
    return original;
  }
  constexpr char kError[] = "An exception was thrown";
  firefox_membrane::ReportError(worlds, kError, error);
  v8::Local<v8::Value> page_error =
      blink::FirefoxInvalidStateError(worlds.viewed, kError);
  if (!page_error.IsEmpty()) {
    return page_error;
  }
  v8::Context::Scope scope(worlds.viewed);
  return v8::Exception::Error(
      gin::StringToV8(v8::Isolate::GetCurrent(), kError));
}

// Settles `resolver`, the page's promise that stands for the content script's.
template <bool fulfilled>
void SettleForPage(const CallInfo& info) {
  Link link = ReadLink(info.DataV2().As<v8::Value>());
  const Worlds& worlds = link.worlds;
  if (!IsAlive(worlds.viewer)) {
    return;
  }
  v8::Local<v8::Promise::Resolver> resolver =
      link.original.As<v8::Promise::Resolver>();
  v8::Local<v8::Value> value =
      fulfilled ? ToPage(worlds, info[0]) : ErrorToPage(worlds, info[0]);
  v8::Local<v8::Value> error;
  Try(worlds.viewed, &error, [&] {
    return (fulfilled ? resolver->Resolve(worlds.viewed, value)
                      : resolver->Reject(worlds.viewed, value))
        .IsJust();
  });
}

// An empty handle if the script is being stopped.
v8::Local<v8::Object> NewPromise(const Worlds& worlds,
                                 v8::Local<v8::Promise> promise) {
  v8::Local<v8::Promise::Resolver> resolver;
  v8::Local<v8::Value> error;
  if (!Try(
          worlds.viewed, &error,
          [&] {
            return v8::Promise::Resolver::New(worlds.viewed).ToLocal(&resolver);
          }) ||
      !Try(worlds.viewer, &error, [&] {
        v8::Local<v8::Context> context = worlds.viewer;
        v8::Local<v8::Value> link = LinkValue(worlds, resolver);
        return !promise
                    ->Then(context,
                           NewFunction(context, &SettleForPage<true>, link),
                           NewFunction(context, &SettleForPage<false>, link))
                    .IsEmpty();
      })) {
    return v8::Local<v8::Object>();
  }
  return resolver->GetPromise();
}

// The page's Proxy for `new window.Proxy(target, handler)` with two of the
// page's objects, which makes a Proxy of the page's in Firefox. An empty handle
// for another Proxy.
v8::Local<v8::Object> NewPageProxy(const Worlds& worlds,
                                   v8::Local<v8::Proxy> proxy) {
  v8::Local<v8::Value> target = proxy->GetTarget();
  v8::Local<v8::Value> handler = proxy->GetHandler();
  if (!target->IsObject() || !handler->IsObject()) {
    return v8::Local<v8::Object>();
  }
  v8::Local<v8::Object> page_target =
      ViewedObject(worlds, target.As<v8::Object>());
  v8::Local<v8::Object> page_handler =
      ViewedObject(worlds, handler.As<v8::Object>());
  if (page_target.IsEmpty() || page_handler.IsEmpty()) {
    return v8::Local<v8::Object>();
  }
  v8::Context::Scope scope(worlds.viewed);
  return v8::Proxy::New(worlds.viewed, page_target, page_handler)
      .ToLocalChecked();
}

// Whether `object` is one of the two functions that V8 makes to settle a
// promise. `await` and Promise.resolve() pass them to the `then` of a page's
// promise. V8 has no better sign of them: a function without a script or a
// name.
bool IsSettler(const Worlds& worlds, v8::Local<v8::Object> object) {
  if (!object->IsFunction() || object->IsProxy() || object->IsConstructor()) {
    return false;
  }
  v8::Local<v8::Function> function = object.As<v8::Function>();
  v8::Local<v8::Value> name = function->GetName();
  if (function->ScriptId() != v8::UnboundScript::kNoScriptId ||
      !function->GetBoundFunction()->IsUndefined() || !name->IsString() ||
      name.As<v8::String>()->Length() != 0) {
    return false;
  }
  v8::Local<v8::Value> length;
  v8::Local<v8::Value> error;
  return Try(worlds.viewer, &error,
             [&] {
               return function
                   ->Get(worlds.viewer,
                         gin::StringToSymbol(v8::Isolate::GetCurrent(),
                                             "length"))
                   .ToLocal(&length);
             }) &&
         length->IsInt32() && length.As<v8::Int32>()->Value() == 1;
}

v8::Local<v8::Function> NewExportedFunction(
    const Worlds& worlds,
    v8::Local<v8::Context> realm,
    v8::Local<v8::Object> function,
    v8::Local<v8::Value> name = v8::Local<v8::Value>(),
    bool allow_cross_origin_arguments = false);

// Whether `object` is a page's own. A content script has only views of these, so
// one that comes without a view was never the content script's.
bool IsOfPage(v8::Local<v8::Object> object) {
  v8::Local<v8::Context> context;
  return object->GetCreationContext(v8::Isolate::GetCurrent())
             .ToLocal(&context) &&
         blink::IsFirefoxPageContext(context);
}

// What the page gets for the content script's `value`: the table in the header.
v8::Local<v8::Value> ToPage(const Worlds& worlds, v8::Local<v8::Value> value) {
  if (!value->IsObject()) {
    return value;
  }
  if (value == worlds.viewer->Global()) {
    return worlds.viewed->Global();
  }
  v8::Local<v8::Object> object = value.As<v8::Object>();
  if (v8::Local<v8::Object> original = ViewedObject(worlds, object);
      !original.IsEmpty()) {
    return original;
  }
  if (IsOfPage(object)) {
    return object;
  }
  if (v8::Local<v8::Object> dom_object =
          blink::FirefoxDOMObjectIn(worlds.viewed, object);
      !dom_object.IsEmpty()) {
    return dom_object;
  }
  v8::Local<v8::Object> stand_in =
      GetPaired(worlds, worlds.viewer, object, kStandInKey);
  if (!stand_in.IsEmpty()) {
    return stand_in;
  }
  if (object->IsPromise()) {
    stand_in = NewPromise(worlds, object.As<v8::Promise>());
  } else if (object->IsProxy()) {
    stand_in = NewPageProxy(worlds, object.As<v8::Proxy>());
  } else if (IsSettler(worlds, object)) {
    stand_in = NewExportedFunction(worlds, worlds.viewed, object);
  }
  if (stand_in.IsEmpty()) {
    stand_in = NewOpaque(worlds, object);
  }
  AddPaired(worlds, worlds.viewer, object, kStandInKey, stand_in);
  SetPrivateObject(worlds.viewed, stand_in,
                   static_cast<const PageRules*>(worlds.rules)->original_key,
                   object);
  return stand_in;
}

v8::MaybeLocal<v8::Value> MaybeToPage(const Worlds& worlds,
                                      v8::Local<v8::Value> value) {
  return ToPage(worlds, value);
}

// ---- From the page to the content script.

// What a view gives for the page's `value`. In Firefox too, everything that a
// script gets from an unwrapped object is unwrapped.
v8::Local<v8::Value> ToUnwrapped(const Worlds& worlds,
                                 v8::Local<v8::Value> value) {
  if (!value->IsObject()) {
    return value;
  }
  v8::Local<v8::Object> object = value.As<v8::Object>();
  v8::Local<v8::Object> original = GetPrivateObject(
      worlds.viewed, object,
      static_cast<const PageRules*>(worlds.rules)->original_key);
  return original.IsEmpty() ? View(worlds, object) : original;
}

// What an exported function gets for the page's `value`: a DOM object as the
// content script has it, for which Firefox has an Xray wrapper, else a view.
v8::Local<v8::Value> ToContentScript(const Worlds& worlds,
                                     v8::Local<v8::Value> value) {
  if (value->IsObject()) {
    if (value == worlds.viewed->Global()) {
      return worlds.viewer->Global();
    }
    if (v8::Local<v8::Object> dom_object =
            blink::FirefoxDOMObjectIn(worlds.viewer, value.As<v8::Object>());
        !dom_object.IsEmpty()) {
      if (GetPaired(worlds, worlds.viewer, dom_object, kPageDOMObjectKey)
              .IsEmpty()) {
        AddPaired(worlds, worlds.viewer, dom_object, kPageDOMObjectKey,
                  value.As<v8::Object>());
      }
      return dom_object;
    }
  }
  return ToUnwrapped(worlds, value);
}

// A world has the same `world_id` in every frame of this process.
const PageRules& PageRulesFor(int32_t world_id) {
  // Views keep pointers to these.
  static base::NoDestructor<std::map<int32_t, PageRules>> all;
  auto [it, added] = all->try_emplace(world_id);
  PageRules& rules = it->second;
  if (added) {
    rules.to_viewer = &ToUnwrapped;
    rules.error_to_viewer = &ToContentScript;
    rules.to_viewed = &MaybeToPage;
    rules.is_page = true;
    const std::string world = base::NumberToString(world_id);
    rules.view_key = base::StrCat({"dubnaPageView:", world});
    rules.traps_key = "dubnaPageTraps";
    rules.original_key = base::StrCat({"dubnaPageOriginal:", world});
  }
  return rules;
}

// ---- The content script's functions.

// The content script of `context` and its page, or nullopt, with an error
// thrown, if the document is gone. Made at the first use: a page without
// scripts has no context until then.
std::optional<Worlds> WorldsOf(v8::Local<v8::Context> context) {
  ScriptContext* script_context = GetScriptContextFromV8Context(context);
  if (!script_context || !script_context->is_valid() ||
      !script_context->web_frame()) {
    firefox_membrane::ThrowDeadObjectError(context);
    return std::nullopt;
  }
  v8::Local<v8::Object> link =
      GetPrivateObject(context, context->Global(), kPageKey);
  if (!link.IsEmpty()) {
    return ReadLink(link).worlds;
  }
  blink::WebLocalFrame* frame = script_context->web_frame();
  v8::Local<v8::Context> page = frame->MainWorldScriptContext();
  CHECK(!page.IsEmpty());
  Worlds worlds = firefox_membrane::Connect(
      context, page, PageRulesFor(frame->GetScriptContextWorldId(context)));
  SetPrivateObject(context, context->Global(), kPageKey,
                   LinkValue(worlds, worlds.anchor));
  return worlds;
}

std::optional<Worlds> CurrentWorlds() {
  return WorldsOf(v8::Isolate::GetCurrent()->GetCurrentContext());
}

// The page's own for the content script's interface `object`, such as
// HTMLElement, or for its prototype. An empty handle for another object.
v8::Local<v8::Object> PageInterface(const Worlds& worlds,
                                    v8::Local<v8::Object> object) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Local<v8::String> prototype_name =
      gin::StringToSymbol(isolate, "prototype");
  const bool is_prototype = !object->IsFunction();
  v8::Local<v8::Value> constructor = object;
  v8::Local<v8::Value> name;
  v8::Local<v8::Value> error;
  // The content script knows the interface by this name too. A function of its
  // own, which may be a global as well, has a `prototype` that can be replaced.
  if (!Try(worlds.viewer, &error, [&] {
        v8::Local<v8::Context> context = worlds.viewer;
        v8::Local<v8::Value> named;
        v8::Local<v8::Value> prototype;
        if (is_prototype &&
            (!object
                  ->HasOwnProperty(context,
                                   gin::StringToSymbol(isolate, "constructor"))
                  .FromMaybe(false) ||
             !object->Get(context, gin::StringToSymbol(isolate, "constructor"))
                  .ToLocal(&constructor) ||
             !constructor->IsFunction() ||
             !constructor.As<v8::Object>()
                  ->Get(context, prototype_name)
                  .ToLocal(&prototype))) {
          return false;
        }
        name = constructor.As<v8::Function>()->GetName();
        return name->IsString() && (!is_prototype || prototype == object) &&
               (constructor.As<v8::Object>()
                    ->GetPropertyAttributes(context, prototype_name)
                    .FromMaybe(v8::None) &
                v8::ReadOnly) &&
               context->Global()->Get(context, name).ToLocal(&named) &&
               named == constructor;
      })) {
    return v8::Local<v8::Object>();
  }
  v8::Local<v8::Value> result;
  if (!Try(worlds.viewed, &error,
           [&] {
             v8::Local<v8::Context> context = worlds.viewed;
             return context->Global()->Get(context, name).ToLocal(&result) &&
                    (!is_prototype ||
                     (result->IsObject() && result.As<v8::Object>()
                                                ->Get(context, prototype_name)
                                                .ToLocal(&result)));
           }) ||
      !result->IsObject()) {
    return v8::Local<v8::Object>();
  }
  return result.As<v8::Object>();
}

// Whether both contexts are of the same script's world, each in its own frame.
// Their security tokens may differ (SeparateFirefoxUserScripts()).
bool IsSameWorld(v8::Local<v8::Context> one, v8::Local<v8::Context> other) {
  ScriptContext* contexts[] = {GetScriptContextFromV8Context(one),
                               GetScriptContextFromV8Context(other)};
  for (ScriptContext* context : contexts) {
    if (!context || !context->is_valid() || !context->web_frame()) {
      return false;
    }
  }
  return contexts[0]->web_frame()->GetScriptContextWorldId(one) ==
         contexts[1]->web_frame()->GetScriptContextWorldId(other);
}

// The context of the same content script in the frame that `object` is from, if
// that is another frame of the page's origin, else an empty handle.
v8::Local<v8::Context> OtherFrameOf(const Worlds& worlds,
                                    v8::Local<v8::Object> object) {
  v8::Local<v8::Context> context;
  return object->GetCreationContext(v8::Isolate::GetCurrent())
                     .ToLocal(&context) &&
                 context != worlds.viewer &&
                 IsSameWorld(context, worlds.viewer)
             ? context
             : v8::Local<v8::Context>();
}

// The page's object that the content script's `object` stands for, or an empty
// handle if it is the content script's own.
v8::Local<v8::Object> PageObject(const Worlds& worlds,
                                 v8::Local<v8::Object> object) {
  if (object == worlds.viewer->Global()) {
    return worlds.viewed->Global();
  }
  if (v8::Local<v8::Object> original = ViewedObject(worlds, object);
      !original.IsEmpty()) {
    return original;
  }
  if (v8::Local<v8::Object> dom_object =
          blink::FirefoxDOMObjectIn(worlds.viewed, object);
      !dom_object.IsEmpty()) {
    return dom_object;
  }
  // Only the frame itself knows its interfaces.
  const v8::Local<v8::Context> frame = OtherFrameOf(worlds, object);
  if (frame.IsEmpty()) {
    return PageInterface(worlds, object);
  }
  const std::optional<Worlds> frame_worlds = WorldsOf(frame);
  return frame_worlds ? PageInterface(*frame_worlds, object)
                      : v8::Local<v8::Object>();
}

// The context of the page or frame that the content script's `target` is from,
// in which the page's new objects for it are made. An empty handle, with
// `message` thrown, if that is one of another origin.
v8::Local<v8::Context> TargetRealm(const Worlds& worlds,
                                   v8::Local<v8::Object> target,
                                   const char* message) {
  v8::Local<v8::Object> object = PageObject(worlds, target);
  if (object.IsEmpty()) {
    return worlds.viewed;
  }
  v8::Local<v8::Context> realm =
      blink::FirefoxPageContextOf(worlds.viewed, object);
  if (realm.IsEmpty()) {
    ThrowError(worlds.viewer, message);
  }
  return realm;
}

// get wrappedJSObject()
void GetWrappedJSObject(const CallInfo& info) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Local<v8::Context> current = isolate->GetCurrentContext();
  v8::Local<v8::Context> caller = isolate->GetIncumbentContext();
  // `frame.contentWindow.wrappedJSObject` runs the frame's getter, but the view
  // is the caller's.
  std::optional<Worlds> worlds =
      WorldsOf(IsSameWorld(caller, current) ? caller : current);
  if (!worlds) {
    return;
  }
  if (v8::Local<v8::Object> object = PageObject(*worlds, info.This());
      !object.IsEmpty()) {
    info.GetReturnValue().Set(View(*worlds, object));
  }
}

// A call by the page of the function that stands for the content script's.
// Returns false, with what the page gets as the exception in `result`, if that
// one throws.
bool CallForPage(const CallInfo& info, v8::Local<v8::Value>* result) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  Link link = ReadLink(info.DataV2().As<v8::Value>());
  const Worlds& worlds = link.worlds;
  if (!IsAlive(worlds.viewer)) {
    *result = firefox_membrane::NewDeadObjectError(worlds.viewed);
    return false;
  }
  // Firefox's check, before the function runs.
  const bool allow_cross_origin_arguments =
      info.DataV2()
          .As<v8::Value>()
          .As<v8::Array>()
          ->Get(worlds.viewed, kAllowCrossOrigin)
          .ToLocalChecked()
          ->IsTrue();
  auto may_pass = [&](v8::Local<v8::Value> value) {
    return allow_cross_origin_arguments || !value->IsObject() ||
           blink::FirefoxPageMayUse(worlds.viewed, value.As<v8::Object>());
  };
  bool may_pass_all = info.IsConstructCall() || may_pass(info.This());
  v8::LocalVector<v8::Value> args(isolate);
  for (int i = 0; i < info.Length(); ++i) {
    may_pass_all = may_pass_all && may_pass(info[i]);
    args.push_back(ToContentScript(worlds, info[i]));
  }
  if (!may_pass_all) {
    v8::Context::Scope scope(worlds.viewed);
    *result = v8::Exception::Error(gin::StringToV8(
        isolate, "Permission denied to pass object to exported function"));
    return false;
  }
  v8::Local<v8::Value> receiver = ToContentScript(worlds, info.This());

  v8::Local<v8::Function> function = link.original.As<v8::Function>();
  v8::Local<v8::Context> context = worlds.viewer;
  const int count = static_cast<int>(args.size());
  v8::Local<v8::Value> value;
  v8::Local<v8::Value> error;
  if (!Try(context, &error, [&] {
        // `function` may be the browser's own, so no script of this world is
        // running.
        v8::Context::BackupIncumbentScope incumbent_scope(context);
        if (!info.IsConstructCall()) {
          return function->Call(context, receiver, count, args.data())
              .ToLocal(&value);
        }
        v8::Local<v8::Object> instance;
        if (!function->NewInstance(context, count, args.data())
                 .ToLocal(&instance)) {
          return false;
        }
        value = instance;
        return true;
      })) {
    if (!error.IsEmpty()) {
      *result = ErrorToPage(worlds, error);
    }
    return false;
  }
  *result = ToPage(worlds, value);
  return true;
}

void CallContentScript(const CallInfo& info) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Local<v8::Value> result;
  bool returned = false;
  {
    // No error that V8 makes on the way, such as one for a full stack, may
    // reach the page: it can be one of the content scripts' world.
    v8::TryCatch try_catch(isolate);
    returned = CallForPage(info, &result);
    if (try_catch.HasTerminated()) {
      return;
    }
    if (try_catch.HasCaught()) {
      returned = false;
      result = v8::Local<v8::Value>();
    }
  }
  if (returned) {
    info.GetReturnValue().Set(result);
  } else if (!result.IsEmpty()) {
    isolate->ThrowException(result);
  } else {
    ThrowError(isolate->GetCurrentContext(), "An exception was thrown");
  }
}

// The page's function, made in the context `realm` of a page, that calls the
// content script's `function`.
v8::Local<v8::Function> NewExportedFunction(
    const Worlds& worlds,
    v8::Local<v8::Context> realm,
    v8::Local<v8::Object> function,
    v8::Local<v8::Value> name,
    bool allow_cross_origin_arguments) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Local<v8::Value> error;
  v8::Local<v8::Value> length;
  Try(worlds.viewer, &error, [&] {
    return function->Get(worlds.viewer, gin::StringToSymbol(isolate, "length"))
        .ToLocal(&length);
  });
  if (name.IsEmpty()) {
    name = function.As<v8::Function>()->GetName();
  }
  v8::Context::Scope scope(realm);
  v8::Local<v8::Value> data = LinkValue(worlds, function);
  std::ignore = data.As<v8::Object>()->CreateDataProperty(
      realm, kAllowCrossOrigin,
      v8::Boolean::New(isolate, allow_cross_origin_arguments));
  v8::Local<v8::Function> exported =
      v8::Function::New(
          realm, &CallContentScript, data,
          !length.IsEmpty() && length->IsInt32()
              ? length.As<v8::Int32>()->Value()
              : 0,
          function->IsConstructor() ? v8::ConstructorBehavior::kAllow
                                    : v8::ConstructorBehavior::kThrow)
          .ToLocalChecked();
  if (name->IsString()) {
    exported->SetName(name.As<v8::String>());
  }
  return exported;
}

// Clones a content script's value for the page, as Firefox's cloneInto() does.
class Cloner {
 public:
  // The clones are objects of the context `realm` of a page.
  Cloner(const Worlds& worlds,
         v8::Local<v8::Context> realm,
         bool clone_functions,
         bool wrap_reflectors)
      : worlds_(worlds),
        realm_(realm),
        clone_functions_(clone_functions),
        wrap_reflectors_(wrap_reflectors),
        clones_(v8::Map::New(v8::Isolate::GetCurrent())) {}

  // The page's value, or an empty handle with an error thrown.
  v8::MaybeLocal<v8::Value> Clone(v8::Local<v8::Value> value,
                                  int levels = kCloneLevels) {
    if (value->IsSymbol()) {
      return Fail();
    }
    if (!value->IsObject()) {
      return value;
    }
    v8::Isolate* isolate = v8::Isolate::GetCurrent();
    v8::Local<v8::Object> object = value.As<v8::Object>();
    v8::Local<v8::Object> of_user_script;
    v8::Local<v8::Context> user_script;
    const bool is_of_user_script = ReadWholeFirefoxUserScriptObject(
        worlds_.viewer, &object, &of_user_script, &user_script);
    v8::Local<v8::Value> known;
    if (clones_->Get(worlds_.viewer, object).ToLocal(&known) &&
        known->IsObject()) {
      return known;
    }
    if (is_of_user_script) {
      return levels == 0 ? Fail()
                         : CloneProperties(object, of_user_script, user_script,
                                           levels);
    }
    // A view reads as the content script's objects do. Only what kind of object
    // it is has to come from the original.
    v8::Local<v8::Object> viewed = ViewedObject(worlds_, object);
    // Reading the page's own object here would run its getters and hand what
    // they throw to the content script.
    if (viewed.IsEmpty() && IsOfPage(object)) {
      return Fail();
    }
    v8::Local<v8::Object> source = viewed.IsEmpty() ? object : viewed;
    v8::Local<v8::Context> source_context =
        viewed.IsEmpty() ? worlds_.viewer : worlds_.viewed;

    if (source->IsFunction()) {
      if (!clone_functions_) {
        ThrowError(worlds_.viewer,
                   "Permission denied to pass a Function via structured clone");
        return v8::MaybeLocal<v8::Value>();
      }
      return Remember(object, NewExportedFunction(worlds_, realm_, object));
    }
    if (blink::WebBlob blob = blink::WebBlob::FromV8Value(isolate, source);
        !blob.IsNull()) {
      v8::Context::Scope scope(realm_);
      return Remember(object, blob.ToV8Value(isolate).As<v8::Object>());
    }
    // Views of one buffer stay so.
    if (source->IsArrayBufferView()) {
      v8::Local<v8::ArrayBufferView> view = source.As<v8::ArrayBufferView>();
      v8::Local<v8::Value> buffer = view->GetBuffer();
      if (!viewed.IsEmpty()) {
        buffer = ToUnwrapped(worlds_, buffer);
      }
      if (!Clone(buffer, levels).ToLocal(&buffer)) {
        return v8::MaybeLocal<v8::Value>();
      }
      // A getter of the page may have made the buffer longer since it was
      // cloned, and a DataView beyond its end stops the process.
      if (!buffer->IsArrayBuffer() ||
          view->ByteOffset() + view->ByteLength() >
              buffer.As<v8::ArrayBuffer>()->ByteLength()) {
        return Fail();
      }
      v8::Context::Scope scope(realm_);
      return Remember(object,
                      blink::NewFirefoxPageBufferView(
                                  view, buffer.As<v8::ArrayBuffer>()));
    }
    // V8 doesn't tell a buffer from a DOM object here.
    if (source->IsApiWrapper() && !source->IsArrayBuffer() &&
        !source->IsSharedArrayBuffer()) {
      return wrap_reflectors_ ? ToPage(worlds_, object) : Fail();
    }
    if (source->IsPromise() || source->IsProxy() || levels == 0) {
      return Fail();
    }
    if (source->IsMap()) {
      return CloneMap(object, source.As<v8::Map>()->AsArray(), levels);
    }
    if (source->IsSet()) {
      return CloneSet(object, source.As<v8::Set>()->AsArray(), levels);
    }
    if (IsPlainFirefoxObject(source)) {
      return CloneProperties(object, source, source_context, levels);
    }
    return CloneByV8(object, source, source_context);
  }

 private:
  v8::MaybeLocal<v8::Value> Fail() {
    ThrowError(worlds_.viewer,
               "Encountered unsupported value type writing stack-scoped "
               "structured clone");
    return v8::MaybeLocal<v8::Value>();
  }

  v8::Local<v8::Object> Remember(v8::Local<v8::Object> object,
                                 v8::Local<v8::Object> clone) {
    std::ignore = clones_->Set(worlds_.viewer, object, clone);
    return clone;
  }

  v8::MaybeLocal<v8::Value> CloneByV8(v8::Local<v8::Object> object,
                                      v8::Local<v8::Object> source,
                                      v8::Local<v8::Context> source_context) {
    v8::Local<v8::Value> clone =
        CloneFirefoxValue(source_context, source, realm_);
    if (clone.IsEmpty() || !clone->IsObject()) {
      return Fail();
    }
    return Remember(object, clone.As<v8::Object>());
  }

  v8::MaybeLocal<v8::Value> CloneProperties(
      v8::Local<v8::Object> object,
      v8::Local<v8::Object> source,
      v8::Local<v8::Context> source_context,
      int levels) {
    v8::Local<v8::Array> names;
    if (!object
             ->GetOwnPropertyNames(worlds_.viewer,
                                   static_cast<v8::PropertyFilter>(
                                       v8::ONLY_ENUMERABLE | v8::SKIP_SYMBOLS),
                                   v8::KeyConversionMode::kConvertToString)
             .ToLocal(&names)) {
      return v8::MaybeLocal<v8::Value>();
    }
    // Only V8 can tell a plain object from an array's or a string's iterator,
    // which has no properties either and can't be cloned.
    if (names->Length() == 0 && !source->IsArray()) {
      return CloneByV8(object, source, source_context);
    }
    v8::Local<v8::Object> clone;
    {
      v8::Context::Scope scope(realm_);
      clone = source->IsArray()
                  ? NewArrayLike(realm_, source.As<v8::Array>())
                  : v8::Object::New(v8::Isolate::GetCurrent());
    }
    Remember(object, clone);
    for (uint32_t i = 0; i < names->Length(); ++i) {
      v8::Local<v8::Name> name =
          names->Get(worlds_.viewer, i).ToLocalChecked().As<v8::Name>();
      // A getter may have removed it, and a prototype may have one too.
      bool has = false;
      if (!object->HasOwnProperty(worlds_.viewer, name).To(&has)) {
        return v8::MaybeLocal<v8::Value>();
      }
      if (!has) {
        continue;
      }
      v8::Local<v8::Value> item;
      if (!object->Get(worlds_.viewer, name).ToLocal(&item) ||
          !Clone(item, levels - 1).ToLocal(&item)) {
        return v8::MaybeLocal<v8::Value>();
      }
      v8::Context::Scope scope(realm_);
      std::ignore = clone->CreateDataProperty(realm_, name, item);
    }
    return clone;
  }

  // `entries` has each key and then its value, of the content script's world or
  // of the page's.
  v8::MaybeLocal<v8::Value> CloneMap(v8::Local<v8::Object> object,
                                     v8::Local<v8::Array> entries,
                                     int levels) {
    v8::Local<v8::Map> clone;
    {
      v8::Context::Scope scope(realm_);
      clone = v8::Map::New(v8::Isolate::GetCurrent());
    }
    Remember(object, clone);
    for (uint32_t i = 0; i + 1 < entries->Length(); i += 2) {
      v8::Local<v8::Value> key;
      v8::Local<v8::Value> value;
      if (!CloneEntry(object, entries, i, levels).ToLocal(&key) ||
          !CloneEntry(object, entries, i + 1, levels).ToLocal(&value)) {
        return v8::MaybeLocal<v8::Value>();
      }
      v8::Context::Scope scope(realm_);
      std::ignore = clone->Set(realm_, key, value);
    }
    return clone;
  }

  v8::MaybeLocal<v8::Value> CloneSet(v8::Local<v8::Object> object,
                                     v8::Local<v8::Array> entries,
                                     int levels) {
    v8::Local<v8::Set> clone;
    {
      v8::Context::Scope scope(realm_);
      clone = v8::Set::New(v8::Isolate::GetCurrent());
    }
    Remember(object, clone);
    for (uint32_t i = 0; i < entries->Length(); ++i) {
      v8::Local<v8::Value> value;
      if (!CloneEntry(object, entries, i, levels).ToLocal(&value)) {
        return v8::MaybeLocal<v8::Value>();
      }
      v8::Context::Scope scope(realm_);
      std::ignore = clone->Add(realm_, value);
    }
    return clone;
  }

  v8::MaybeLocal<v8::Value> CloneEntry(v8::Local<v8::Object> object,
                                       v8::Local<v8::Array> entries,
                                       uint32_t index,
                                       int levels) {
    v8::Local<v8::Value> entry =
        entries->Get(worlds_.viewer, index).ToLocalChecked();
    if (!ViewedObject(worlds_, object).IsEmpty()) {
      entry = ToUnwrapped(worlds_, entry);
    }
    return Clone(entry, levels - 1);
  }

  const Worlds worlds_;
  const v8::Local<v8::Context> realm_;
  const bool clone_functions_;
  const bool wrap_reflectors_;
  // From the content script's objects to the page's. No script gets it.
  v8::Local<v8::Map> clones_;
};

// The property `name` of the content script's `options`. Stays empty if there
// is none. Returns false with an error thrown.
bool ReadOption(v8::Local<v8::Context> context,
                v8::Local<v8::Value> options,
                const char* name,
                v8::Local<v8::Value>* value) {
  if (!options->IsObject()) {
    return true;
  }
  v8::Local<v8::Object> object = options.As<v8::Object>();
  v8::Local<v8::String> key =
      gin::StringToSymbol(v8::Isolate::GetCurrent(), name);
  bool has = false;
  return object->Has(context, key).To(&has) &&
         (!has || object->Get(context, key).ToLocal(value));
}

bool ReadBooleanOption(v8::Local<v8::Context> context,
                       v8::Local<v8::Value> options,
                       const char* name,
                       bool* value) {
  v8::Local<v8::Value> option;
  if (!ReadOption(context, options, name, &option)) {
    return false;
  }
  if (option.IsEmpty()) {
    return true;
  }
  if (!option->IsBoolean()) {
    ThrowError(context,
               base::StrCat({"Expected a boolean value for property ", name}));
    return false;
  }
  *value = option->IsTrue();
  return true;
}

// Reads defineAs, which stays empty if `options` don't have it.
bool ReadDefineAs(v8::Local<v8::Context> context,
                  v8::Local<v8::Value> options,
                  v8::Local<v8::Value>* name) {
  if (!ReadOption(context, options, "defineAs", name)) {
    return false;
  }
  if (!name->IsEmpty() && !(*name)->IsString()) {
    ThrowError(context, "defineAs must be a string");
    return false;
  }
  return true;
}

// Checks the arguments that these functions have in common. `options`, the
// argument at `options_index`, may be left out.
bool CheckArguments(const CallInfo& info,
                    v8::Local<v8::Context> context,
                    int options_index) {
  if (info.Length() < options_index) {
    ThrowError(context, base::StrCat({"Function requires at least ",
                                      options_index == 1 ? "1 argument"
                                                         : "2 arguments"}));
    return false;
  }
  if (!info[options_index]->IsUndefined() && !info[options_index]->IsObject()) {
    ThrowError(context, "Expected the 2nd argument (options) to be an object");
    return false;
  }
  return true;
}

// Defines the page's `value` as the property `name` of `scope`, the target of
// exportFunction() or createObjectIn(). Returns false with an error thrown.
bool DefineIn(const Worlds& worlds,
              v8::Local<v8::Object> scope,
              v8::Local<v8::String> name,
              v8::Local<v8::Object> value) {
  v8::Local<v8::Object> page_scope = PageObject(worlds, scope);
  // The content script's own object gets what the script can use.
  const bool is_own = page_scope.IsEmpty();
  v8::Local<v8::Context> context = is_own ? worlds.viewer : worlds.viewed;
  v8::Local<v8::Object> target = is_own ? scope : page_scope;
  if (target->IsProxy()) {
    ThrowError(worlds.viewer,
               "Defining property on proxy object is not allowed");
    return false;
  }
  v8::PropertyDescriptor descriptor(is_own ? View(worlds, value) : value,
                                    /*writable=*/true);
  descriptor.set_enumerable(true);
  descriptor.set_configurable(true);
  bool defined = false;
  v8::Local<v8::Value> error;
  if (!Try(context, &error, [&] {
        return target->DefineProperty(context, name, descriptor).To(&defined);
      })) {
    if (!error.IsEmpty()) {
      v8::Isolate::GetCurrent()->ThrowException(
          is_own ? error : ToContentScript(worlds, error));
    }
    return false;
  }
  if (!defined) {
    ThrowError(
        worlds.viewer,
        base::StrCat({"can't redefine non-configurable property \"",
                      gin::V8ToString(v8::Isolate::GetCurrent(), name), "\""}));
  }
  return defined;
}

// cloneInto(value, targetScope, {cloneFunctions, wrapReflectors})
void CloneInto(const CallInfo& info) {
  std::optional<Worlds> worlds = CurrentWorlds();
  bool clone_functions = false;
  bool wrap_reflectors = false;
  if (!worlds || !CheckArguments(info, worlds->viewer, 2) ||
      !ReadBooleanOption(worlds->viewer, info[2], "cloneFunctions",
                         &clone_functions) ||
      !ReadBooleanOption(worlds->viewer, info[2], "wrapReflectors",
                         &wrap_reflectors)) {
    return;
  }
  if (!info[1]->IsObject()) {
    ThrowError(worlds->viewer, "Invalid argument");
    return;
  }
  v8::Local<v8::Value> clone;
  if (ExportToFirefoxUserScript(worlds->viewer, info[0], info[1], &clone)) {
    if (!clone.IsEmpty()) {
      info.GetReturnValue().Set(clone);
    }
    return;
  }
  v8::Local<v8::Context> realm =
      TargetRealm(*worlds, info[1].As<v8::Object>(),
                  "Permission denied to clone object into scope");
  if (!realm.IsEmpty() &&
      Cloner(*worlds, realm, clone_functions, wrap_reflectors)
          .Clone(info[0])
          .ToLocal(&clone)) {
    info.GetReturnValue().Set(ToUnwrapped(*worlds, clone));
  }
}

// exportFunction(function, targetScope, {defineAs, allowCrossOriginArguments})
void ExportFunction(const CallInfo& info) {
  std::optional<Worlds> worlds = CurrentWorlds();
  bool allow_cross_origin_arguments = false;
  v8::Local<v8::Value> name;
  if (!worlds || !CheckArguments(info, worlds->viewer, 2) ||
      !ReadDefineAs(worlds->viewer, info[2], &name) ||
      !ReadBooleanOption(worlds->viewer, info[2], "allowCrossOriginArguments",
                         &allow_cross_origin_arguments)) {
    return;
  }
  if (!info[0]->IsObject() || !info[1]->IsObject()) {
    ThrowError(worlds->viewer, "Invalid argument");
    return;
  }
  if (!info[0]->IsFunction()) {
    ThrowError(worlds->viewer, "First argument must be a function");
    return;
  }
  v8::Local<v8::Value> exported;
  if (ExportToFirefoxUserScript(worlds->viewer, info[0], info[1], &exported,
                                name)) {
    if (!exported.IsEmpty()) {
      info.GetReturnValue().Set(exported);
    }
    return;
  }
  v8::Local<v8::Context> realm =
      TargetRealm(*worlds, info[1].As<v8::Object>(),
                  "Permission denied to export function into scope");
  if (realm.IsEmpty()) {
    return;
  }
  v8::Local<v8::Function> page_function =
      NewExportedFunction(*worlds, realm, info[0].As<v8::Object>(), name,
                          allow_cross_origin_arguments);
  if (!name.IsEmpty() && !DefineIn(*worlds, info[1].As<v8::Object>(),
                                   name.As<v8::String>(), page_function)) {
    return;
  }
  info.GetReturnValue().Set(View(*worlds, page_function));
}

// createObjectIn(targetScope, {defineAs})
void CreateObjectIn(const CallInfo& info) {
  std::optional<Worlds> worlds = CurrentWorlds();
  v8::Local<v8::Value> name;
  if (!worlds || !CheckArguments(info, worlds->viewer, 1) ||
      !ReadDefineAs(worlds->viewer, info[1], &name)) {
    return;
  }
  if (!info[0]->IsObject()) {
    ThrowError(worlds->viewer, "Expected an object as the target scope");
    return;
  }
  v8::Local<v8::Context> realm =
      TargetRealm(*worlds, info[0].As<v8::Object>(),
                  "Permission denied to create object in the target scope");
  if (realm.IsEmpty()) {
    return;
  }
  v8::Local<v8::Object> object;
  {
    v8::Context::Scope scope(realm);
    object = v8::Object::New(v8::Isolate::GetCurrent());
  }
  if (!name.IsEmpty() && !DefineIn(*worlds, info[0].As<v8::Object>(),
                                   name.As<v8::String>(), object)) {
    return;
  }
  info.GetReturnValue().Set(View(*worlds, object));
}

// XPCNativeWrapper(value): the opposite of `wrappedJSObject`.
void WrapNative(const CallInfo& info) {
  std::optional<Worlds> worlds = CurrentWorlds();
  if (!worlds) {
    return;
  }
  if (info.Length() < 1) {
    ThrowError(worlds->viewer, "wrong number of arguments");
    return;
  }
  info.GetReturnValue().Set(info[0]);
  if (info[0]->IsObject()) {
    v8::Local<v8::Object> original =
        ViewedObject(*worlds, info[0].As<v8::Object>());
    if (!original.IsEmpty()) {
      info.GetReturnValue().Set(ToContentScript(*worlds, original));
    }
  } else if (info.IsConstructCall()) {
    ThrowError(worlds->viewer, "XPCNativeWrapper can only wrap objects");
  }
}

// XPCNativeWrapper.unwrap(value)
void Unwrap(const CallInfo& info) {
  std::optional<Worlds> worlds = CurrentWorlds();
  if (!worlds) {
    return;
  }
  if (info.Length() != 1) {
    ThrowError(worlds->viewer, "wrong number of arguments");
    return;
  }
  info.GetReturnValue().Set(info[0]);
  if (info[0]->IsObject()) {
    v8::Local<v8::Object> object =
        PageObject(*worlds, info[0].As<v8::Object>());
    if (!object.IsEmpty()) {
      info.GetReturnValue().Set(View(*worlds, object));
    }
  }
}

// get adoptedStyleSheets().wrappedJSObject. The document or shadow root is in
// the data.
void GetPageStyleSheets(const CallInfo& info) {
  std::optional<Worlds> worlds = CurrentWorlds();
  if (!worlds) {
    return;
  }
  v8::Local<v8::Object> owner = info.DataV2().As<v8::Value>().As<v8::Object>();
  v8::Local<v8::Object> object = PageObject(*worlds, owner);
  v8::Local<v8::Value> sheets;
  if (!object.IsEmpty() &&
      View(*worlds, object)
          ->Get(worlds->viewer, gin::StringToSymbol(v8::Isolate::GetCurrent(),
                                                    "adoptedStyleSheets"))
          .ToLocal(&sheets)) {
    info.GetReturnValue().Set(sheets);
  }
}

// get adoptedStyleSheets(), with the browser's getter in the data. It returns a
// Proxy of an array, which has no interface to put `wrappedJSObject` on.
void GetStyleSheets(const CallInfo& info) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Local<v8::Context> context = isolate->GetCurrentContext();
  v8::Local<v8::Value> sheets;
  if (!info.DataV2()
           .As<v8::Value>()
           .As<v8::Function>()
           ->Call(context, info.This(), 0, nullptr)
           .ToLocal(&sheets)) {
    return;
  }
  info.GetReturnValue().Set(sheets);
  v8::Local<v8::String> name = gin::StringToSymbol(isolate, "wrappedJSObject");
  v8::Local<v8::Value> array;
  if (sheets->IsProxy()) {
    array = sheets.As<v8::Proxy>()->GetTarget();
  }
  if (!array.IsEmpty() && array->IsObject() &&
      !array.As<v8::Object>()->HasOwnProperty(context, name).FromMaybe(true)) {
    array.As<v8::Object>()->SetAccessorProperty(
        name, NewFunction(context, &GetPageStyleSheets, info.This()),
        v8::Local<v8::Function>(), v8::DontEnum);
  }
}

}  // namespace

v8::Local<v8::Value> FirefoxPageObjectFor(v8::Local<v8::Context> owner,
                                          v8::Local<v8::Context> other,
                                          v8::Local<v8::Object> object) {
  v8::Local<v8::Object> link_value = GetPrivateObject(owner, object, kLinkKey);
  if (link_value.IsEmpty()) {
    return v8::Local<v8::Value>();
  }
  Link link = ReadLink(link_value);
  if (!link.worlds.rules->is_page) {
    return v8::Local<v8::Value>();
  }
  if (!IsAlive(other)) {
    return v8::Undefined(v8::Isolate::GetCurrent());
  }
  return ToContentScript(*WorldsOf(other), link.original);
}

bool IsPlainFirefoxObject(v8::Local<v8::Object> object) {
  return !(object->IsArrayBuffer() || object->IsSharedArrayBuffer() ||
           object->IsBigIntObject() || object->IsBooleanObject() ||
           object->IsDate() || object->IsGeneratorObject() ||
           object->IsMapIterator() || object->IsNativeError() ||
           object->IsNumberObject() || object->IsRegExp() ||
           object->IsSetIterator() || object->IsStringObject() ||
           object->IsSymbolObject() || object->IsWasmMemoryObject() ||
           object->IsWasmModuleObject() || object->IsWeakMap() ||
           object->IsWeakRef() || object->IsWeakSet());
}

void AddFirefoxPageObjects(ScriptContext* script_context) {
  const Extension* extension = script_context->extension();
  if (!extension || !IsFirefoxAddOn(*extension) ||
      (script_context->context_type() != mojom::ContextType::kContentScript &&
       script_context->context_type() != mojom::ContextType::kUserScript)) {
    return;
  }
  v8::Isolate* isolate = script_context->isolate();
  v8::Local<v8::Context> context = script_context->v8_context();
  v8::Context::Scope context_scope(context);
  v8::MicrotasksScope microtasks_scope(
      context, v8::MicrotasksScope::kDoNotRunMicrotasks);
  v8::Local<v8::Object> global = context->Global();

  auto new_function = [&](const char* name, v8::FunctionCallback callback,
                          int length, v8::ConstructorBehavior behavior) {
    v8::Local<v8::Function> function =
        v8::Function::New(context, callback, v8::Local<v8::Value>(), length,
                          behavior)
            .ToLocalChecked();
    function->SetName(gin::StringToSymbol(isolate, name));
    return function;
  };
  auto add = [&](v8::Local<v8::Object> object, const char* name,
                 v8::Local<v8::Function> function, int attributes) {
    std::ignore = object->DefineOwnProperty(
        context, gin::StringToSymbol(isolate, name), function,
        static_cast<v8::PropertyAttribute>(attributes));
  };
  constexpr auto kThrow = v8::ConstructorBehavior::kThrow;
  if (!IsFirefoxUserScriptContext(*script_context)) {
    add(global, "cloneInto", new_function("cloneInto", &CloneInto, 3, kThrow),
        v8::DontEnum);
    add(global, "exportFunction",
        new_function("exportFunction", &ExportFunction, 3, kThrow),
        v8::DontEnum);
    add(global, "createObjectIn",
        new_function("createObjectIn", &CreateObjectIn, 2, kThrow),
        v8::DontEnum);
  }
  v8::Local<v8::Function> wrapper = new_function(
      "XPCNativeWrapper", &WrapNative, 1, v8::ConstructorBehavior::kAllow);
  constexpr int kFixed = v8::DontEnum | v8::ReadOnly | v8::DontDelete;
  add(wrapper, "unwrap", new_function("unwrap", &Unwrap, 1, kThrow), kFixed);
  add(global, "XPCNativeWrapper", wrapper, kFixed);

  v8::Local<v8::String> unwrap_name =
      gin::StringToSymbol(isolate, "wrappedJSObject");
  v8::Local<v8::Function> unwrap_getter =
      new_function("get wrappedJSObject", &GetWrappedJSObject, 0, kThrow);
  global->SetAccessorProperty(unwrap_name, unwrap_getter);

  // No script has run in `context` yet.
  auto get = [&](v8::Local<v8::Object> object, const char* name) {
    v8::Local<v8::Value> value;
    return object->Get(context, gin::StringToSymbol(isolate, name))
                       .ToLocal(&value) &&
                   value->IsObject()
               ? value.As<v8::Object>()
               : v8::Local<v8::Object>();
  };
  for (const char* name : kUnwrappableInterfaces) {
    v8::Local<v8::Object> constructor = get(global, name);
    if (constructor.IsEmpty()) {
      continue;
    }
    constructor->SetAccessorProperty(unwrap_name, unwrap_getter,
                                     v8::Local<v8::Function>(), v8::DontEnum);
    if (v8::Local<v8::Object> prototype = get(constructor, "prototype");
        !prototype.IsEmpty()) {
      prototype->SetAccessorProperty(unwrap_name, unwrap_getter,
                                     v8::Local<v8::Function>(), v8::DontEnum);
    }
  }

  for (const char* name : {"Document", "ShadowRoot"}) {
    v8::Local<v8::Object> constructor = get(global, name);
    v8::Local<v8::Object> prototype =
        constructor.IsEmpty() ? constructor : get(constructor, "prototype");
    v8::Local<v8::String> sheets_name =
        gin::StringToSymbol(isolate, "adoptedStyleSheets");
    v8::Local<v8::Value> descriptor;
    if (prototype.IsEmpty() ||
        !prototype->GetOwnPropertyDescriptor(context, sheets_name)
             .ToLocal(&descriptor) ||
        !descriptor->IsObject()) {
      continue;
    }
    v8::Local<v8::Object> getter = get(descriptor.As<v8::Object>(), "get");
    v8::Local<v8::Object> setter = get(descriptor.As<v8::Object>(), "set");
    if (getter.IsEmpty() || setter.IsEmpty()) {
      continue;
    }
    prototype->SetAccessorProperty(
        sheets_name, NewFunction(context, &GetStyleSheets, getter),
        setter.As<v8::Function>());
  }
}

}  // namespace extensions
