// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/firefox_user_script_membrane.h"

#include <string>
#include <tuple>

#include "base/no_destructor.h"
#include "base/strings/strcat.h"
#include "extensions/renderer/bindings/firefox_storage_clone.h"
#include "extensions/renderer/firefox_membrane.h"
#include "extensions/renderer/firefox_page_objects.h"
#include "gin/converter.h"
#include "third_party/blink/public/web/web_blob.h"
#include "third_party/blink/public/web/web_node.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-function-callback.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-json.h"
#include "v8/include/v8-microtask-queue.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-promise.h"
#include "v8/include/v8-proxy.h"
#include "v8/include/v8-value.h"

namespace extensions {

namespace {

using firefox_membrane::CallInfo;
using firefox_membrane::ClassName;
using firefox_membrane::GetPrivateObject;
using firefox_membrane::kLinkKey;
using firefox_membrane::KnownView;
using firefox_membrane::Link;
using firefox_membrane::LinkValue;
using firefox_membrane::NewArrayLike;
using firefox_membrane::NewFunction;
using firefox_membrane::PropertyNames;
using firefox_membrane::ReadLink;
using firefox_membrane::SetPrivateObject;
using firefox_membrane::ThrowError;
using firefox_membrane::Try;
using firefox_membrane::View;
using firefox_membrane::Waive;
using firefox_membrane::Worlds;

// How deep a copy goes. An object below that is a view.
constexpr int kCopyLevels = 100;

// ---- From the user script to the api_script.

// The user script's value that the api_script's `value` stands for, or an empty
// handle if the user script may not have `value`.
v8::MaybeLocal<v8::Value> ToUser(const Worlds& worlds,
                                 v8::Local<v8::Value> value) {
  if (!value->IsObject()) {
    return value;
  }
  if (value == worlds.viewer->Global()) {
    return worlds.viewed->Global();
  }
  if (v8::Local<v8::Value> page_object = FirefoxPageObjectFor(
          worlds.viewer, worlds.viewed, value.As<v8::Object>());
      !page_object.IsEmpty()) {
    return page_object;
  }
  v8::Local<v8::Object> link_value =
      GetPrivateObject(worlds.viewer, value.As<v8::Object>(), kLinkKey);
  if (!link_value.IsEmpty()) {
    // One user script doesn't get another's objects.
    Link link = ReadLink(link_value);
    return link.worlds.anchor == worlds.anchor
               ? v8::MaybeLocal<v8::Value>(link.original)
               : v8::MaybeLocal<v8::Value>();
  }
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  blink::WebNode node = blink::WebNode::FromV8Value(isolate, value);
  if (node.IsNull()) {
    return v8::MaybeLocal<v8::Value>();
  }
  v8::Context::Scope scope(worlds.viewed);
  return node.ToV8Value(isolate);
}

v8::Local<v8::Value> ToApi(const Worlds& worlds, v8::Local<v8::Value> value);
v8::Local<v8::Value> ToWaived(const Worlds& worlds, v8::Local<v8::Value> value);

// The rules of `wrappedJSObject`: what comes out of such a view is one too, so
// that the api_script finds the functions in it.
const firefox_membrane::Rules& WaivedRules() {
  static const base::NoDestructor<firefox_membrane::Rules> rules(
      {.to_viewer = &ToWaived,
       .error_to_viewer = &ToApi,
       .to_viewed = &ToUser,
       .view_key = "dubnaUserScriptWaivedView",
       .traps_key = "dubnaUserScriptTraps"});
  return *rules;
}

const firefox_membrane::Rules& UserScriptRules() {
  static const base::NoDestructor<firefox_membrane::Rules> rules(
      {.to_viewer = &ToApi,
       .error_to_viewer = &ToApi,
       .to_viewed = &ToUser,
       .waived = &WaivedRules(),
       .view_key = "dubnaUserScriptView",
       .traps_key = "dubnaUserScriptTraps"});
  return *rules;
}

bool IsOfUserScript(const Link& link) {
  return link.worlds.rules == &UserScriptRules() ||
         link.worlds.rules == &WaivedRules();
}

// Whether the copy of `original`, the user script's, gets its properties one by
// one.
bool IsCopiedByProperty(const Worlds& worlds, v8::Local<v8::Object> original) {
  return original->IsArray() || ClassName(worlds.viewed, original) == "Object";
}

// The first read of `wrappedJSObject` of a copy.
void GetWaived(v8::Local<v8::Name> name,
               const v8::PropertyCallbackInfo<v8::Value>& info) {
  Link link = ReadLink(info.DataV2().As<v8::Value>());
  info.GetReturnValue().Set(View(Waive(link.worlds), link.original));
}

// The user script's Object.prototype.
v8::Local<v8::Object> UserObjectPrototype(const Worlds& worlds) {
  v8::Context::Scope scope(worlds.viewed);
  return v8::Object::New(v8::Isolate::GetCurrent())
      ->GetPrototype()
      .As<v8::Object>();
}

// Opaque()'s traps.
void GetPrototypeOfOpaqueArray(const CallInfo& info) {
  const Worlds worlds = ReadLink(info.DataV2().As<v8::Value>()).worlds;
  info.GetReturnValue().Set(View(worlds, UserObjectPrototype(worlds)));
}

void GetOfOpaqueArray(const CallInfo& info) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Local<v8::Value> value;
  // An array can't be without the property.
  if (!info[1]->StrictEquals(gin::StringToSymbol(isolate, "length")) &&
      info[0]
          .As<v8::Object>()
          ->Get(isolate->GetCurrentContext(), info[1])
          .ToLocal(&value)) {
    info.GetReturnValue().Set(value);
  }
}

// Settles `resolver`, the promise of the api_script's that stands for the user
// script's promise.
template <bool fulfilled>
void SettleForApi(const CallInfo& info) {
  Link link = ReadLink(info.DataV2().As<v8::Value>());
  v8::Local<v8::Promise::Resolver> resolver =
      link.original.As<v8::Promise::Resolver>();
  v8::Local<v8::Value> value = ToApi(link.worlds, info[0]);
  v8::Context::Scope scope(link.worlds.viewer);
  std::ignore = fulfilled ? resolver->Resolve(link.worlds.viewer, value)
                          : resolver->Reject(link.worlds.viewer, value);
}

v8::Local<v8::Value> PromiseToApi(const Worlds& worlds,
                                  v8::Local<v8::Promise> promise) {
  v8::Local<v8::Promise::Resolver> resolver;
  v8::Local<v8::Value> error;
  if (!Try(worlds.viewer, &error, [&] {
        return v8::Promise::Resolver::New(worlds.viewer).ToLocal(&resolver);
      })) {
    return v8::Undefined(v8::Isolate::GetCurrent());
  }
  Try(worlds.viewed, &error, [&] {
    v8::Local<v8::Value> link = LinkValue(worlds, resolver);
    return !promise
                ->Then(worlds.viewed,
                       NewFunction(worlds.viewed, &SettleForApi<true>, link),
                       NewFunction(worlds.viewed, &SettleForApi<false>, link))
                .IsEmpty();
  });
  return resolver->GetPromise();
}

// Copies the user script's value for the api_script. An object that is in it
// twice, or in itself, is one object in the copy too.
//
// As Firefox's Xray wrappers, a copy lacks what the user script could deceive
// the api_script with: functions, getters, Proxies and properties that hide one
// of Object.prototype's or Array.prototype's. Its `wrappedJSObject` has them.
// In Firefox the api_script also sees later changes. A copy doesn't, since only
// a Proxy could, and the browser's functions, such as runtime.sendMessage(),
// refuse a Proxy.
class Copier {
 public:
  explicit Copier(const Worlds& worlds) : worlds_(worlds) {
    v8::Context::Scope scope(worlds_.viewer);
    copies_ = v8::Map::New(v8::Isolate::GetCurrent());
  }

  v8::Local<v8::Value> Copy(v8::Local<v8::Value> value, int levels) {
    if (!value->IsObject()) {
      return value;
    }
    v8::Isolate* isolate = v8::Isolate::GetCurrent();
    if (value == worlds_.viewed->Global()) {
      return worlds_.viewer->Global();
    }
    if (v8::Local<v8::Value> page_object = FirefoxPageObjectFor(
            worlds_.viewed, worlds_.viewer, value.As<v8::Object>());
        !page_object.IsEmpty()) {
      return page_object;
    }
    if (blink::WebNode node = blink::WebNode::FromV8Value(isolate, value);
        !node.IsNull()) {
      v8::Context::Scope scope(worlds_.viewer);
      return node.ToV8Value(isolate);
    }
    // A Blob or a File, which the browser's own functions take as it is only.
    if (blink::WebBlob blob = blink::WebBlob::FromV8Value(isolate, value);
        !blob.IsNull()) {
      v8::Context::Scope scope(worlds_.viewer);
      v8::Local<v8::Value> same = blob.ToV8Value(isolate);
      SetPrivateObject(worlds_.viewer, same.As<v8::Object>(), kLinkKey,
                       LinkValue(worlds_, value));
      return same;
    }
    if (value->IsPromise()) {
      return PromiseToApi(worlds_, value.As<v8::Promise>());
    }
    v8::Local<v8::Object> original = value.As<v8::Object>();
    if (value->IsFunction() || original->IsApiWrapper()) {
      return View(worlds_, original);
    }
    if (value->IsProxy()) {
      return Opaque(original);
    }
    // What export() made has a view.
    if (v8::Local<v8::Object> view = KnownView(worlds_, original);
        !view.IsEmpty()) {
      return view;
    }
    v8::Local<v8::Value> copy;
    if (copies_->Get(worlds_.viewer, original).ToLocal(&copy) &&
        copy->IsObject()) {
      return copy;
    }
    if (levels == 0) {
      return View(worlds_, original);
    }
    if (original->GetPrototype()->IsNull() &&
        original == UserObjectPrototype(worlds_)) {
      return View(worlds_, original);
    }
    if (IsCopiedByProperty(worlds_, original)) {
      return CopyProperties(original, levels);
    }
    copy = CloneFirefoxValue(worlds_.viewed, value, worlds_.viewer);
    if (copy.IsEmpty()) {
      return View(worlds_, original);
    }
    Remember(original, copy.As<v8::Object>());
    return copy;
  }

 private:
  v8::Local<v8::Value> CopyProperties(v8::Local<v8::Object> original,
                                      int levels) {
    v8::Local<v8::Object> copy;
    {
      v8::Context::Scope scope(worlds_.viewer);
      copy = original->IsArray()
                 ? NewArrayLike(worlds_.viewer, original.As<v8::Array>())
                 : v8::Object::New(v8::Isolate::GetCurrent());
    }
    Remember(original, copy);
    v8::Isolate* isolate = v8::Isolate::GetCurrent();
    for (v8::Local<v8::Name> name : PropertyNames(worlds_.viewed, original)) {
      v8::Local<v8::Value> item;
      v8::Local<v8::Value> error;
      bool is_hidden = true;
      if (!Try(worlds_.viewer, &error,
               [&] {
                 return copy->Has(worlds_.viewer, name).To(&is_hidden);
               }) ||
          is_hidden || !Try(worlds_.viewed, &error, [&] {
            // V8 made the descriptor, so its `value` is no getter.
            v8::Local<v8::Value> descriptor;
            return original->GetOwnPropertyDescriptor(worlds_.viewed, name)
                       .ToLocal(&descriptor) &&
                   descriptor->IsObject() &&
                   descriptor.As<v8::Object>()
                       ->HasOwnProperty(worlds_.viewed,
                                        gin::StringToSymbol(isolate, "value"))
                       .FromMaybe(false) &&
                   descriptor.As<v8::Object>()
                       ->Get(worlds_.viewed,
                             gin::StringToSymbol(isolate, "value"))
                       .ToLocal(&item);
          }) ||
          item->IsFunction() || item->IsProxy()) {
        continue;
      }
      item = Copy(item, levels - 1);
      v8::Context::Scope scope(worlds_.viewer);
      std::ignore = copy->CreateDataProperty(worlds_.viewer, name, item);
    }
    return copy;
  }

  // What Firefox gives for a Proxy: an object, or an array, in which nothing is
  // to be seen.
  v8::Local<v8::Value> Opaque(v8::Local<v8::Object> original) {
    v8::Isolate* isolate = v8::Isolate::GetCurrent();
    v8::Context::Scope scope(worlds_.viewer);
    if (!firefox_membrane::IsArray(original)) {
      v8::Local<v8::Object> opaque = v8::Object::New(isolate);
      Remember(original, opaque);
      return opaque;
    }
    v8::Local<v8::Object> target = v8::Array::New(isolate);
    v8::Local<v8::Object> plain = v8::Object::New(isolate);
    std::ignore = target->SetPrototype(worlds_.viewer, plain->GetPrototype());
    Remember(original, target);
    v8::Local<v8::Object> traps =
        v8::Object::New(isolate, v8::Null(isolate), nullptr, nullptr, 0);
    std::ignore = traps->CreateDataProperty(
        worlds_.viewer, gin::StringToSymbol(isolate, "get"),
        NewFunction(worlds_.viewer, &GetOfOpaqueArray,
                    v8::Undefined(isolate)));
    std::ignore = traps->CreateDataProperty(
        worlds_.viewer, gin::StringToSymbol(isolate, "getPrototypeOf"),
        NewFunction(worlds_.viewer, &GetPrototypeOfOpaqueArray,
                    LinkValue(worlds_, original)));
    v8::Local<v8::Proxy> opaque =
        v8::Proxy::New(worlds_.viewer, target, traps).ToLocalChecked();
    SetPrivateObject(worlds_.viewer, opaque, kLinkKey,
                     LinkValue(worlds_, original));
    return opaque;
  }

  // The copy goes back to the user script as the original.
  void Remember(v8::Local<v8::Object> original, v8::Local<v8::Object> copy) {
    v8::Context::Scope scope(worlds_.viewer);
    std::ignore = copies_->Set(worlds_.viewer, original, copy);
    v8::Local<v8::Value> link = LinkValue(worlds_, original);
    SetPrivateObject(worlds_.viewer, copy, kLinkKey, link);
    std::ignore = copy->SetLazyDataProperty(
        worlds_.viewer,
        gin::StringToSymbol(v8::Isolate::GetCurrent(), "wrappedJSObject"),
        &GetWaived, link, v8::DontEnum);
  }

  const Worlds worlds_;
  v8::Local<v8::Map> copies_;
};

// What the api_script gets for the user script's `value`.
v8::Local<v8::Value> ToApi(const Worlds& worlds, v8::Local<v8::Value> value) {
  if (!value->IsObject()) {
    return value;
  }
  return Copier(worlds).Copy(value, kCopyLevels);
}

// The same through a `wrappedJSObject`.
v8::Local<v8::Value> ToWaived(const Worlds& worlds,
                              v8::Local<v8::Value> value) {
  v8::Local<v8::Value> api_value = value;
  if (value->IsObject()) {
    // DOM objects, the window and promises are the same either way, and have no
    // link.
    const bool is_plain =
        value->IsFunction() || value->IsProxy() ||
        (!value->IsPromise() && !value.As<v8::Object>()->IsApiWrapper());
    api_value = is_plain && value != worlds.viewed->Global()
                    ? View(worlds, value.As<v8::Object>())
                    : ToApi(worlds, value);
  }
  return api_value;
}

// ---- From the api_script to the user script.

// What the user script gets when the api_script throws `error`, or its promise
// rejects with it: the error itself if the user script may have it, else a
// general one, with the api_script's in the console.
v8::Local<v8::Value> ErrorToUser(const Worlds& worlds,
                                 v8::Local<v8::Value> error) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Local<v8::Value> user_error;
  if (ToUser(worlds, error).ToLocal(&user_error)) {
    return user_error;
  }
  constexpr char kError[] = "An unexpected apiScript error occurred";
  firefox_membrane::ReportError(worlds, kError, error);
  v8::Context::Scope scope(worlds.viewed);
  return v8::Exception::Error(gin::StringToV8(isolate, kError));
}

// Sets `user_value` to the user script's value of `result`, what a function of
// the api_script returned. Returns false, with an error of the user script's in
// it, if the user script may not have `result`.
bool ResultToUser(const Worlds& worlds,
                  v8::Local<v8::Value> result,
                  v8::Local<v8::Value>* user_value) {
  if (ToUser(worlds, result).ToLocal(user_value)) {
    return true;
  }
  v8::Context::Scope scope(worlds.viewed);
  *user_value = v8::Exception::Error(
      gin::StringToV8(v8::Isolate::GetCurrent(),
                      "Return value not accessible to the userScript"));
  return false;
}

// Settles `resolver`, the promise of the user script's that stands for the
// api_script's promise.
template <bool fulfilled>
void SettleForUser(const CallInfo& info) {
  Link link = ReadLink(info.DataV2().As<v8::Value>());
  v8::Local<v8::Promise::Resolver> resolver =
      link.original.As<v8::Promise::Resolver>();
  v8::Local<v8::Value> value;
  bool resolve = false;
  if (fulfilled) {
    resolve = ResultToUser(link.worlds, info[0], &value);
  } else {
    value = ErrorToUser(link.worlds, info[0]);
  }
  v8::Context::Scope scope(link.worlds.viewed);
  std::ignore = resolve ? resolver->Resolve(link.worlds.viewed, value)
                        : resolver->Reject(link.worlds.viewed, value);
}

// A call of the user script's function that stands for the api_script's, which
// is in the data.
void CallApi(const CallInfo& info) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  Link link = ReadLink(info.DataV2().As<v8::Value>());
  const Worlds& worlds = link.worlds;
  v8::LocalVector<v8::Value> args(isolate);
  for (int i = 0; i < info.Length(); ++i) {
    args.push_back(ToApi(worlds, info[i]));
  }
  v8::Local<v8::Value> result;
  v8::Local<v8::Value> error;
  if (!Try(worlds.viewer, &error, [&] {
        return link.original.As<v8::Function>()
            ->Call(worlds.viewer, v8::Undefined(isolate),
                   static_cast<int>(args.size()), args.data())
            .ToLocal(&result);
      })) {
    if (!error.IsEmpty()) {
      isolate->ThrowException(ErrorToUser(worlds, error));
    }
    return;
  }

  if (result->IsPromise()) {
    v8::Local<v8::Promise::Resolver> resolver;
    if (!v8::Promise::Resolver::New(worlds.viewed).ToLocal(&resolver)) {
      return;
    }
    Try(worlds.viewer, &error, [&] {
      v8::Local<v8::Value> data = LinkValue(worlds, resolver);
      return !result.As<v8::Promise>()
                  ->Then(
                      worlds.viewer,
                      NewFunction(worlds.viewer, &SettleForUser<true>, data),
                      NewFunction(worlds.viewer, &SettleForUser<false>, data))
                  .IsEmpty();
    });
    info.GetReturnValue().Set(resolver->GetPromise());
    return;
  }

  v8::Local<v8::Value> user_value;
  if (ResultToUser(worlds, result, &user_value)) {
    info.GetReturnValue().Set(user_value);
  } else {
    isolate->ThrowException(user_value);
  }
}

void ExportProperties(const Worlds& worlds,
                      v8::Local<v8::Object> source,
                      v8::Local<v8::Object> target);

// Makes the user script's value for the api_script's `value`, as Firefox's
// export() does: a function that calls the api_script's, an object whose
// properties are exported when they are read, or an array. An empty handle,
// with `error` set, if `value` is or has in an array something else, such as
// arrays `levels` deep: an array may be in itself.
v8::MaybeLocal<v8::Value> Export(const Worlds& worlds,
                                 v8::Local<v8::Value> value,
                                 std::string* error,
                                 int levels = kCopyLevels) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Local<v8::Value> accessible;
  if (ToUser(worlds, value).ToLocal(&accessible)) {
    return accessible;
  }
  v8::Local<v8::Object> source = value.As<v8::Object>();
  if (source->IsFunction() && !source->IsProxy()) {
    v8::Context::Scope scope(worlds.viewed);
    return NewFunction(worlds.viewed, &CallApi, LinkValue(worlds, source));
  }
  const std::string class_name = ClassName(worlds.viewer, source);
  if (class_name == "Object") {
    v8::Context::Scope scope(worlds.viewed);
    v8::Local<v8::Object> object = v8::Object::New(isolate);
    ExportProperties(worlds, source, object);
    return object;
  }
  if (!source->IsArray() || levels == 0) {
    *error =
        base::StrCat({class_name, " cannot be exported to the userScript"});
    return v8::MaybeLocal<v8::Value>();
  }

  v8::Local<v8::Object> array;
  {
    v8::Context::Scope scope(worlds.viewed);
    array = NewArrayLike(worlds.viewed, source.As<v8::Array>());
  }
  for (v8::Local<v8::Name> name : PropertyNames(worlds.viewer, source)) {
    v8::Local<v8::Value> item;
    v8::Local<v8::Value> thrown;
    if (!Try(worlds.viewer, &thrown,
             [&] { return source->Get(worlds.viewer, name).ToLocal(&item); })) {
      continue;
    }
    v8::Local<v8::Value> user_item;
    if (!Export(worlds, item, error, levels - 1).ToLocal(&user_item)) {
      *error = base::StrCat({"Error accessing disallowed element at index \"",
                             gin::V8ToString(isolate, name), "\""});
      return v8::MaybeLocal<v8::Value>();
    }
    v8::Context::Scope scope(worlds.viewed);
    std::ignore = array->CreateDataProperty(worlds.viewed, name, user_item);
  }
  return array;
}

// The first read of an exported object's property. V8 then keeps the value in
// the property.
void ExportedProperty(v8::Local<v8::Name> name,
                      const v8::PropertyCallbackInfo<v8::Value>& info) {
  Link link = ReadLink(info.DataV2().As<v8::Value>());
  std::string error;
  v8::Local<v8::Value> value;
  if (Export(link.worlds, link.original, &error).ToLocal(&value)) {
    info.GetReturnValue().Set(value);
    return;
  }
  ThrowError(
      link.worlds.viewed,
      base::StrCat({"Error accessing disallowed property \"",
                    gin::V8ToString(v8::Isolate::GetCurrent(), name), "\""}));
}

// Exports the properties of the api_script's `source` to the user script's
// object `target`.
void ExportProperties(const Worlds& worlds,
                      v8::Local<v8::Object> source,
                      v8::Local<v8::Object> target) {
  for (v8::Local<v8::Name> name : PropertyNames(worlds.viewer, source)) {
    v8::Local<v8::Value> value;
    v8::Local<v8::Value> error;
    if (!Try(worlds.viewer, &error, [&] {
          return source->Get(worlds.viewer, name).ToLocal(&value);
        })) {
      continue;
    }
    Try(worlds.viewed, &error, [&] {
      v8::Local<v8::Value> user_value;
      if (ToUser(worlds, value).ToLocal(&user_value)) {
        return target->CreateDataProperty(worlds.viewed, name, user_value)
            .IsJust();
      }
      return target
          ->SetLazyDataProperty(worlds.viewed, name, &ExportedProperty,
                                LinkValue(worlds, value))
          .IsJust();
    });
  }
}

// defineGlobals(sourceObject)
void DefineGlobals(const CallInfo& info) {
  Worlds worlds = ReadLink(info.DataV2().As<v8::Value>()).worlds;
  if (!info[0]->IsObject() ||
      ClassName(worlds.viewer, info[0].As<v8::Object>()) != "Object") {
    // Firefox's message.
    ThrowError(worlds.viewer,
               "Invalid sourceObject type, plain object expected.");
    return;
  }
  ExportProperties(worlds, info[0].As<v8::Object>(), worlds.viewed->Global());
}

// What export() of the user script of `worlds` returns for `value`, or an empty
// handle with an error thrown.
v8::Local<v8::Value> ExportAsView(const Worlds& worlds,
                                  v8::Local<v8::Value> value) {
  v8::Local<v8::Value> user_value;
  if (ToUser(worlds, value).ToLocal(&user_value)) {
    return value;
  }
  std::string error;
  if (!Export(worlds, value, &error).ToLocal(&user_value)) {
    ThrowError(worlds.viewer, error);
    return v8::Local<v8::Value>();
  }
  return View(worlds, user_value.As<v8::Object>());
}

// export(value)
void ExportValue(const CallInfo& info) {
  v8::Local<v8::Value> value =
      ExportAsView(ReadLink(info.DataV2().As<v8::Value>()).worlds, info[0]);
  if (!value.IsEmpty()) {
    info.GetReturnValue().Set(value);
  }
}

}  // namespace

v8::Local<v8::Object> CreateFirefoxUserScriptObject(v8::Local<v8::Context> api,
                                                    v8::Local<v8::Context> user,
                                                    std::string_view metadata) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::MicrotasksScope microtasks(api, v8::MicrotasksScope::kDoNotRunMicrotasks);
  Worlds worlds = firefox_membrane::Connect(api, user, UserScriptRules());
  v8::Context::Scope scope(api);
  v8::Local<v8::Object> script = v8::Object::New(isolate);

  v8::Local<v8::Value> metadata_value;
  if (!v8::JSON::Parse(api, gin::StringToV8(isolate, metadata))
           .ToLocal(&metadata_value)) {
    metadata_value = v8::Null(isolate);
  }
  v8::Local<v8::Value> link = LinkValue(worlds, worlds.anchor);
  auto set = [&](const char* name, v8::Local<v8::Value> value) {
    std::ignore = script->CreateDataProperty(
        api, gin::StringToSymbol(isolate, name), value);
  };
  set("metadata", metadata_value);
  set("defineGlobals", NewFunction(api, &DefineGlobals, link));
  set("export", NewFunction(api, &ExportValue, link));
  set("global", View(worlds, user->Global()));
  return script;
}

bool ExportToFirefoxUserScript(v8::Local<v8::Context> api,
                               v8::Local<v8::Value> value,
                               v8::Local<v8::Value> target,
                               v8::Local<v8::Value>* result,
                               v8::Local<v8::Value> name) {
  v8::Local<v8::Object> link;
  if (target->IsObject()) {
    link = GetPrivateObject(api, target.As<v8::Object>(), kLinkKey);
  }
  if (link.IsEmpty() || !IsOfUserScript(ReadLink(link))) {
    return false;
  }
  *result = ExportAsView(ReadLink(link).worlds, value);
  if (result->IsEmpty() || name.IsEmpty()) {
    return true;
  }
  // `target` may be the api_script's copy of the user script's object.
  v8::Local<v8::Object> object =
      View(Waive(ReadLink(link).worlds), ReadLink(link).original);
  bool defined = false;
  if (!object->CreateDataProperty(api, name.As<v8::String>(), *result)
           .To(&defined)) {
    *result = v8::Local<v8::Value>();
  } else if (!defined) {
    ThrowError(
        api,
        base::StrCat({"can't redefine non-configurable property \"",
                      gin::V8ToString(v8::Isolate::GetCurrent(), name), "\""}));
    *result = v8::Local<v8::Value>();
  }
  return true;
}

bool ReadWholeFirefoxUserScriptObject(v8::Local<v8::Context> api,
                                      v8::Local<v8::Object>* object,
                                      v8::Local<v8::Object>* original,
                                      v8::Local<v8::Context>* user) {
  v8::Local<v8::Object> link_value = GetPrivateObject(api, *object, kLinkKey);
  if (link_value.IsEmpty() || !IsOfUserScript(ReadLink(link_value))) {
    return false;
  }
  Link link = ReadLink(link_value);
  if (!link.original->IsProxy() &&
      IsCopiedByProperty(link.worlds, link.original)) {
    *object = View(Waive(link.worlds), link.original);
    *original = link.original;
    *user = link.worlds.viewed;
    return true;
  }
  if ((*object)->IsProxy() && !(*object)->IsFunction()) {
    // A Date and the like behind `wrappedJSObject` clone as their copies.
    *object = ToApi(link.worlds, link.original).As<v8::Object>();
  }
  return false;
}

}  // namespace extensions
