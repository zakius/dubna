// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/firefox_user_script_membrane.h"

#include <algorithm>
#include <memory>
#include <string>
#include <tuple>

#include "base/functional/function_ref.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "extensions/renderer/bindings/firefox_storage_clone.h"
#include "extensions/renderer/console.h"
#include "extensions/renderer/get_script_context.h"
#include "gin/converter.h"
#include "third_party/blink/public/mojom/devtools/console_message.mojom.h"
#include "third_party/blink/public/web/web_blob.h"
#include "third_party/blink/public/web/web_node.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-function-callback.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-json.h"
#include "v8/include/v8-message.h"
#include "v8/include/v8-microtask-queue.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-promise.h"
#include "v8/include/v8-proxy.h"
#include "v8/include/v8-value.h"

namespace extensions {

namespace {

using CallInfo = v8::FunctionCallbackInfo<v8::Value>;

// How deep a copy goes. An object below that is a view.
constexpr int kCopyLevels = 100;

// The private keys. No script sees them, and no Proxy trap or interceptor runs
// for them.
//
// On a view, its Proxy's target and a copy: the Link to the original.
constexpr char kLinkKey[] = "dubnaUserScriptLink";
// On an original: its view.
constexpr char kViewKey[] = "dubnaUserScriptView";
// On an anchor: an object of the api_script's context.
constexpr char kApiKey[] = "dubnaUserScriptApi";
// On the api_script's global: the views' traps.
constexpr char kTrapsKey[] = "dubnaUserScriptTraps";

v8::Local<v8::Private> Key(const char* name) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  return v8::Private::ForApi(isolate, gin::StringToSymbol(isolate, name));
}

// The two contexts of one user script. Functions find them again by `anchor`,
// an object of the user script's context that no script ever gets.
//
// The contexts always come from here, never from a value's own creation
// context: a window of another origin has one too, in which its origin's
// checks would pass.
struct Worlds {
  v8::Local<v8::Context> api;
  v8::Local<v8::Context> user;
  v8::Local<v8::Object> anchor;
};

// An object of one world, as the other world's functions and objects keep it.
struct Link {
  v8::Local<v8::Object> original;
  Worlds worlds;
};

v8::Local<v8::Value> LinkValue(const Worlds& worlds,
                               v8::Local<v8::Value> original) {
  v8::Local<v8::Value> parts[] = {original, worlds.anchor};
  return v8::Array::New(v8::Isolate::GetCurrent(), parts, std::size(parts));
}

Link ReadLink(v8::Local<v8::Value> value) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Local<v8::Context> current = isolate->GetCurrentContext();
  v8::Local<v8::Array> parts = value.As<v8::Array>();
  Link link;
  link.original = parts->Get(current, 0).ToLocalChecked().As<v8::Object>();
  link.worlds.anchor = parts->Get(current, 1).ToLocalChecked().As<v8::Object>();
  link.worlds.user = link.worlds.anchor->GetCreationContextChecked(isolate);
  link.worlds.api =
      link.worlds.anchor->GetPrivate(link.worlds.user, Key(kApiKey))
          .ToLocalChecked()
          .As<v8::Object>()
          ->GetCreationContextChecked(isolate);
  return link;
}

// The private `key` of `object`, an object of `context`'s world, or an empty
// handle: a window of another origin refuses to be asked.
v8::Local<v8::Object> GetPrivateObject(v8::Local<v8::Context> context,
                                       v8::Local<v8::Object> object,
                                       const char* key) {
  v8::Context::Scope scope(context);
  v8::TryCatch try_catch(v8::Isolate::GetCurrent());
  v8::Local<v8::Value> value;
  if (!object->GetPrivate(context, Key(key)).ToLocal(&value) ||
      !value->IsObject()) {
    return v8::Local<v8::Object>();
  }
  return value.As<v8::Object>();
}

void SetPrivateObject(v8::Local<v8::Context> context,
                      v8::Local<v8::Object> object,
                      const char* key,
                      v8::Local<v8::Value> value) {
  v8::Context::Scope scope(context);
  v8::TryCatch try_catch(v8::Isolate::GetCurrent());
  std::ignore = object->SetPrivate(context, Key(key), value);
}

// Runs `operation` in `context`. If it throws, returns false with what it threw
// in `error`, which stays empty when the script is being stopped.
bool Try(v8::Local<v8::Context> context,
         v8::Local<v8::Value>* error,
         base::FunctionRef<bool()> operation) {
  v8::Context::Scope scope(context);
  v8::TryCatch try_catch(v8::Isolate::GetCurrent());
  if (operation()) {
    return true;
  }
  if (try_catch.HasCaught() && !try_catch.HasTerminated()) {
    *error = try_catch.Exception();
  }
  return false;
}

v8::Local<v8::Function> NewFunction(
    v8::Local<v8::Context> context,
    v8::FunctionCallback callback,
    v8::Local<v8::Value> data,
    v8::ConstructorBehavior behavior = v8::ConstructorBehavior::kThrow) {
  return v8::Function::New(context, callback, data, 0, behavior)
      .ToLocalChecked();
}

void ThrowError(v8::Local<v8::Context> context, std::string_view message) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Context::Scope scope(context);
  isolate->ThrowException(
      v8::Exception::Error(gin::StringToV8(isolate, message)));
}

// The class of `value`, an object of `context`'s world, as Firefox's
// getClassName() names it.
std::string ClassName(v8::Local<v8::Context> context,
                      v8::Local<v8::Object> value) {
  if (value->IsProxy()) {
    return "Proxy";
  }
  if (value->IsFunction()) {
    return "Function";
  }
  if (value->IsArray()) {
    return "Array";
  }
  v8::Context::Scope scope(context);
  v8::TryCatch try_catch(v8::Isolate::GetCurrent());
  v8::Local<v8::String> text;
  if (!value->ObjectProtoToString(context).ToLocal(&text)) {
    return "Object";
  }
  // "[object Map]"
  std::string name = gin::V8ToString(v8::Isolate::GetCurrent(), text);
  base::ReplaceFirstSubstringAfterOffset(&name, 0, "[object ", "");
  base::TrimString(name, "]", &name);
  return name;
}

// The names of the enumerable properties of `object` itself.
v8::LocalVector<v8::Name> PropertyNames(v8::Local<v8::Context> context,
                                        v8::Local<v8::Object> object) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Context::Scope scope(context);
  v8::TryCatch try_catch(isolate);
  v8::LocalVector<v8::Name> names(isolate);
  v8::Local<v8::Array> list;
  if (!object
           ->GetOwnPropertyNames(context,
                                 static_cast<v8::PropertyFilter>(
                                     v8::ONLY_ENUMERABLE | v8::SKIP_SYMBOLS),
                                 v8::KeyConversionMode::kConvertToString)
           .ToLocal(&list)) {
    return names;
  }
  for (uint32_t i = 0; i < list->Length(); ++i) {
    names.push_back(list->Get(context, i).ToLocalChecked().As<v8::Name>());
  }
  return names;
}

// An empty array as long as `source`, which may be sparse.
v8::Local<v8::Object> NewArrayLike(v8::Local<v8::Context> context,
                                   v8::Local<v8::Array> source) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Local<v8::Array> array = v8::Array::New(isolate);
  std::ignore =
      array->Set(context, gin::StringToSymbol(isolate, "length"),
                 v8::Integer::NewFromUnsigned(isolate, source->Length()));
  return array;
}

// ---- From the user script to the api_script.

// The user script's value that the api_script's `value` stands for, or an empty
// handle if the user script may not have `value`.
v8::MaybeLocal<v8::Value> ToUser(const Worlds& worlds,
                                 v8::Local<v8::Value> value) {
  if (!value->IsObject()) {
    return value;
  }
  if (value == worlds.api->Global()) {
    return worlds.user->Global();
  }
  v8::Local<v8::Object> link_value =
      GetPrivateObject(worlds.api, value.As<v8::Object>(), kLinkKey);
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
  v8::Context::Scope scope(worlds.user);
  return node.ToV8Value(isolate);
}

v8::Local<v8::Value> ToApi(const Worlds& worlds, v8::Local<v8::Value> value);

// Runs `operation` in the user script's world, and throws what it throws to the
// api_script.
bool InUserWorld(const Worlds& worlds, base::FunctionRef<bool()> operation) {
  v8::Local<v8::Value> error;
  if (Try(worlds.user, &error, operation)) {
    return true;
  }
  if (!error.IsEmpty()) {
    v8::Isolate::GetCurrent()->ThrowException(ToApi(worlds, error));
  }
  return false;
}

// As Firefox's Xray wrappers, a view takes no object of the api_script's own.
bool ToUserOrThrow(const Worlds& worlds,
                   v8::Local<v8::Value> value,
                   v8::Local<v8::Value>* user_value) {
  if (ToUser(worlds, value).ToLocal(user_value)) {
    return true;
  }
  ThrowError(worlds.api,
             "Not allowed to define cross-origin object as property on "
             "[Object] or [Array] XrayWrapper");
  return false;
}

// A call of the view of a user script's function, which is in the data.
void CallView(const CallInfo& info) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  Link link = ReadLink(info.DataV2().As<v8::Value>());
  const Worlds& worlds = link.worlds;
  v8::LocalVector<v8::Value> args(isolate);
  for (int i = 0; i < info.Length(); ++i) {
    v8::Local<v8::Value> arg;
    if (!ToUser(worlds, info[i]).ToLocal(&arg)) {
      // Firefox gives the user script an object that denies every access.
      v8::Context::Scope scope(worlds.user);
      arg = v8::Object::New(isolate);
    }
    args.push_back(arg);
  }
  v8::Local<v8::Value> receiver;
  if (!ToUser(worlds, info.This()).ToLocal(&receiver)) {
    receiver = v8::Undefined(isolate);
  }

  v8::Local<v8::Function> function = link.original.As<v8::Function>();
  v8::Local<v8::Value> result;
  if (InUserWorld(worlds, [&] {
        if (!info.IsConstructCall()) {
          return function
              ->Call(worlds.user, receiver, static_cast<int>(args.size()),
                     args.data())
              .ToLocal(&result);
        }
        v8::Local<v8::Object> instance;
        if (!function
                 ->NewInstance(worlds.user, static_cast<int>(args.size()),
                               args.data())
                 .ToLocal(&instance)) {
          return false;
        }
        result = instance;
        return true;
      })) {
    info.GetReturnValue().Set(ToApi(worlds, result));
  }
}

// The views' Proxy traps, whose first argument is the Proxy's target.

// Whether the target has `key` as a property that can't go, as a constructor
// has "prototype". A Proxy has to report such a property as what it is.
bool IsFixed(const CallInfo& info, v8::Local<v8::Value> key) {
  v8::Local<v8::Context> context =
      v8::Isolate::GetCurrent()->GetCurrentContext();
  v8::Local<v8::Object> target = info[0].As<v8::Object>();
  return target->HasOwnProperty(context, key.As<v8::Name>()).FromMaybe(false) &&
         (target->GetPropertyAttributes(context, key).FromMaybe(v8::None) &
          v8::DontDelete);
}

Link ViewLink(const CallInfo& info) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Local<v8::Context> context = isolate->GetCurrentContext();
  return ReadLink(
      GetPrivateObject(context, info[0].As<v8::Object>(), kLinkKey));
}

void GetTrap(const CallInfo& info) {
  Link view = ViewLink(info);
  v8::Local<v8::Value> value;
  if (InUserWorld(view.worlds, [&] {
        return view.original->Get(view.worlds.user, info[1]).ToLocal(&value);
      })) {
    info.GetReturnValue().Set(ToApi(view.worlds, value));
  }
}

void SetTrap(const CallInfo& info) {
  Link view = ViewLink(info);
  v8::Local<v8::Value> value;
  bool set = false;
  if (ToUserOrThrow(view.worlds, info[2], &value) &&
      InUserWorld(view.worlds, [&] {
        return view.original->Set(view.worlds.user, info[1], value).To(&set);
      })) {
    info.GetReturnValue().Set(set);
  }
}

void HasTrap(const CallInfo& info) {
  Link view = ViewLink(info);
  bool has = false;
  if (InUserWorld(view.worlds, [&] {
        return view.original->Has(view.worlds.user, info[1]).To(&has);
      })) {
    info.GetReturnValue().Set(has || IsFixed(info, info[1]));
  }
}

void DeletePropertyTrap(const CallInfo& info) {
  if (IsFixed(info, info[1])) {
    info.GetReturnValue().Set(false);
    return;
  }
  Link view = ViewLink(info);
  bool deleted = false;
  if (InUserWorld(view.worlds, [&] {
        return view.original->Delete(view.worlds.user, info[1]).To(&deleted);
      })) {
    info.GetReturnValue().Set(deleted);
  }
}

void OwnKeysTrap(const CallInfo& info) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  Link view = ViewLink(info);
  v8::LocalVector<v8::Value> names(isolate);
  if (InUserWorld(view.worlds, [&] {
        v8::Local<v8::Array> list;
        if (!view.original
                 ->GetOwnPropertyNames(view.worlds.user, v8::ALL_PROPERTIES,
                                       v8::KeyConversionMode::kConvertToString)
                 .ToLocal(&list)) {
          return false;
        }
        for (uint32_t i = 0; i < list->Length(); ++i) {
          names.push_back(list->Get(view.worlds.user, i).ToLocalChecked());
        }
        return true;
      })) {
    // A bound function is a constructor without a prototype.
    v8::Local<v8::Value> prototype = gin::StringToSymbol(isolate, "prototype");
    if (IsFixed(info, prototype) && !std::ranges::contains(names, prototype)) {
      names.push_back(prototype);
    }
    info.GetReturnValue().Set(
        v8::Array::New(isolate, names.data(), names.size()));
  }
}

void GetOwnPropertyDescriptorTrap(const CallInfo& info) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  Link view = ViewLink(info);
  v8::Local<v8::Value> source;
  if (!InUserWorld(view.worlds, [&] {
        return view.original
            ->GetOwnPropertyDescriptor(view.worlds.user, info[1].As<v8::Name>())
            .ToLocal(&source);
      })) {
    return;
  }
  const bool fixed = IsFixed(info, info[1]);
  // The target's is a value, so an accessor can't stand for it either.
  if (!source->IsObject() ||
      (fixed && !source.As<v8::Object>()
                     ->HasOwnProperty(view.worlds.user,
                                      gin::StringToSymbol(isolate, "value"))
                     .FromMaybe(false))) {
    v8::Local<v8::Value> own;
    if (fixed &&
        info[0]
            .As<v8::Object>()
            ->GetOwnPropertyDescriptor(view.worlds.api, info[1].As<v8::Name>())
            .ToLocal(&own)) {
      info.GetReturnValue().Set(own);
    }
    return;
  }
  v8::Local<v8::Object> descriptor = v8::Object::New(isolate);
  for (v8::Local<v8::Name> name :
       PropertyNames(view.worlds.user, source.As<v8::Object>())) {
    v8::Local<v8::Value> field;
    if (InUserWorld(view.worlds, [&] {
          return source.As<v8::Object>()
              ->Get(view.worlds.user, name)
              .ToLocal(&field);
        })) {
      std::ignore = descriptor->CreateDataProperty(view.worlds.api, name,
                                                   ToApi(view.worlds, field));
    }
  }
  // A Proxy may not call a property fixed that its target doesn't have, and has
  // to describe one that is fixed there as the target's.
  auto set = [&](const char* name, bool value) {
    std::ignore = descriptor->CreateDataProperty(
        view.worlds.api, gin::StringToSymbol(isolate, name),
        v8::Boolean::New(isolate, value));
  };
  set("configurable", !fixed);
  if (fixed) {
    set("writable", true);
    set("enumerable", false);
  }
  info.GetReturnValue().Set(descriptor);
}

void DefinePropertyTrap(const CallInfo& info) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  Link view = ViewLink(info);
  // V8 makes this object from the caller's descriptor, with its fields only.
  v8::Local<v8::Object> source = info[2].As<v8::Object>();
  auto field = [&](const char* name) {
    v8::Local<v8::String> key = gin::StringToSymbol(isolate, name);
    v8::Local<v8::Value> value;
    if (source->HasOwnProperty(view.worlds.api, key).FromMaybe(false)) {
      std::ignore = source->Get(view.worlds.api, key).ToLocal(&value);
    }
    return value;
  };
  v8::Local<v8::Value> value = field("value");
  v8::Local<v8::Value> get = field("get");
  v8::Local<v8::Value> set = field("set");
  for (v8::Local<v8::Value>* part : {&value, &get, &set}) {
    if (!part->IsEmpty() && !ToUserOrThrow(view.worlds, *part, part)) {
      return;
    }
  }
  std::unique_ptr<v8::PropertyDescriptor> descriptor;
  if (!get.IsEmpty() || !set.IsEmpty()) {
    descriptor = std::make_unique<v8::PropertyDescriptor>(get, set);
  } else if (v8::Local<v8::Value> writable = field("writable");
             !writable.IsEmpty()) {
    descriptor =
        std::make_unique<v8::PropertyDescriptor>(value, writable->IsTrue());
  } else {
    descriptor = std::make_unique<v8::PropertyDescriptor>(value);
  }
  if (v8::Local<v8::Value> enumerable = field("enumerable");
      !enumerable.IsEmpty()) {
    descriptor->set_enumerable(enumerable->IsTrue());
  }
  if (v8::Local<v8::Value> configurable = field("configurable");
      !configurable.IsEmpty()) {
    descriptor->set_configurable(configurable->IsTrue());
  }
  bool defined = false;
  if (InUserWorld(view.worlds, [&] {
        return view.original
            ->DefineProperty(view.worlds.user, info[1].As<v8::Name>(),
                             *descriptor)
            .To(&defined);
      })) {
    info.GetReturnValue().Set(defined);
  }
}

// The handler of every view in the context `api`.
v8::Local<v8::Object> Traps(v8::Local<v8::Context> api) {
  v8::Local<v8::Object> traps = GetPrivateObject(api, api->Global(), kTrapsKey);
  if (!traps.IsEmpty()) {
    return traps;
  }
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Context::Scope scope(api);
  // Without a prototype, where a script could add a trap.
  traps = v8::Object::New(isolate, v8::Null(isolate), nullptr, nullptr, 0);
  constexpr struct {
    const char* name;
    v8::FunctionCallback callback;
  } kTraps[] = {
      {"get", &GetTrap},
      {"set", &SetTrap},
      {"has", &HasTrap},
      {"deleteProperty", &DeletePropertyTrap},
      {"ownKeys", &OwnKeysTrap},
      {"getOwnPropertyDescriptor", &GetOwnPropertyDescriptorTrap},
      {"defineProperty", &DefinePropertyTrap},
  };
  for (const auto& trap : kTraps) {
    std::ignore = traps->CreateDataProperty(
        api, gin::StringToSymbol(isolate, trap.name),
        NewFunction(api, trap.callback, v8::Undefined(isolate)));
  }
  SetPrivateObject(api, api->Global(), kTrapsKey, traps);
  return traps;
}

// The view that `original` has already, or an empty handle. One from the user
// script's world in another frame is a view for that frame's api_script.
v8::Local<v8::Object> KnownView(const Worlds& worlds,
                                v8::Local<v8::Object> original) {
  v8::Local<v8::Object> view =
      GetPrivateObject(worlds.user, original, kViewKey);
  if (view.IsEmpty() ||
      ReadLink(GetPrivateObject(worlds.api, view, kLinkKey)).worlds.anchor !=
          worlds.anchor) {
    return v8::Local<v8::Object>();
  }
  return view;
}

// The api_script's view of the user script's `original`: always the same one,
// so that an api_script can compare callbacks.
v8::Local<v8::Value> View(const Worlds& worlds,
                          v8::Local<v8::Object> original) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Local<v8::Object> known = KnownView(worlds, original);
  if (!known.IsEmpty()) {
    return known;
  }
  v8::Context::Scope scope(worlds.api);
  v8::Local<v8::Value> link = LinkValue(worlds, original);
  v8::Local<v8::Object> target;
  if (original->IsFunction()) {
    // Only a Proxy of a constructor is one.
    target = NewFunction(worlds.api, &CallView, link,
                         original->IsConstructor()
                             ? v8::ConstructorBehavior::kAllow
                             : v8::ConstructorBehavior::kThrow);
  } else {
    target = v8::Object::New(isolate);
  }
  SetPrivateObject(worlds.api, target, kLinkKey, link);
  v8::Local<v8::Proxy> view =
      v8::Proxy::New(worlds.api, target, Traps(worlds.api)).ToLocalChecked();
  SetPrivateObject(worlds.api, view, kLinkKey, link);
  SetPrivateObject(worlds.user, original, kViewKey, view);
  return view;
}

// Settles `resolver`, the promise of the api_script's that stands for the user
// script's promise.
template <bool fulfilled>
void SettleForApi(const CallInfo& info) {
  Link link = ReadLink(info.DataV2().As<v8::Value>());
  v8::Local<v8::Promise::Resolver> resolver =
      link.original.As<v8::Promise::Resolver>();
  v8::Local<v8::Value> value = ToApi(link.worlds, info[0]);
  v8::Context::Scope scope(link.worlds.api);
  std::ignore = fulfilled ? resolver->Resolve(link.worlds.api, value)
                          : resolver->Reject(link.worlds.api, value);
}

v8::Local<v8::Value> PromiseToApi(const Worlds& worlds,
                                  v8::Local<v8::Promise> promise) {
  v8::Local<v8::Promise::Resolver> resolver;
  v8::Local<v8::Value> error;
  if (!Try(worlds.api, &error, [&] {
        return v8::Promise::Resolver::New(worlds.api).ToLocal(&resolver);
      })) {
    return v8::Undefined(v8::Isolate::GetCurrent());
  }
  Try(worlds.user, &error, [&] {
    v8::Local<v8::Value> link = LinkValue(worlds, resolver);
    return !promise
                ->Then(worlds.user,
                       NewFunction(worlds.user, &SettleForApi<true>, link),
                       NewFunction(worlds.user, &SettleForApi<false>, link))
                .IsEmpty();
  });
  return resolver->GetPromise();
}

// Copies the user script's value for the api_script. An object that is in it
// twice, or in itself, is one object in the copy too.
class Copier {
 public:
  explicit Copier(const Worlds& worlds) : worlds_(worlds) {
    v8::Context::Scope scope(worlds_.api);
    copies_ = v8::Map::New(v8::Isolate::GetCurrent());
  }

  v8::Local<v8::Value> Copy(v8::Local<v8::Value> value, int levels) {
    if (!value->IsObject()) {
      return value;
    }
    v8::Isolate* isolate = v8::Isolate::GetCurrent();
    if (value == worlds_.user->Global()) {
      return worlds_.api->Global();
    }
    if (blink::WebNode node = blink::WebNode::FromV8Value(isolate, value);
        !node.IsNull()) {
      v8::Context::Scope scope(worlds_.api);
      return node.ToV8Value(isolate);
    }
    // A Blob or a File, which the browser's own functions take as it is only.
    if (blink::WebBlob blob = blink::WebBlob::FromV8Value(isolate, value);
        !blob.IsNull()) {
      v8::Context::Scope scope(worlds_.api);
      v8::Local<v8::Value> same = blob.ToV8Value(isolate);
      SetPrivateObject(worlds_.api, same.As<v8::Object>(), kLinkKey,
                       LinkValue(worlds_, value));
      return same;
    }
    if (value->IsPromise()) {
      return PromiseToApi(worlds_, value.As<v8::Promise>());
    }
    v8::Local<v8::Object> original = value.As<v8::Object>();
    if (value->IsFunction() || value->IsProxy() || original->IsApiWrapper()) {
      return View(worlds_, original);
    }
    // What export() made has a view.
    if (v8::Local<v8::Object> view = KnownView(worlds_, original);
        !view.IsEmpty()) {
      return view;
    }
    v8::Local<v8::Value> copy;
    if (copies_->Get(worlds_.api, original).ToLocal(&copy) &&
        copy->IsObject()) {
      return copy;
    }
    if (levels == 0) {
      return View(worlds_, original);
    }
    if (original->IsArray() || ClassName(worlds_.user, original) == "Object") {
      return CopyProperties(original, levels);
    }
    copy = CloneFirefoxValue(worlds_.user, value, worlds_.api);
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
      v8::Context::Scope scope(worlds_.api);
      copy = original->IsArray()
                 ? NewArrayLike(worlds_.api, original.As<v8::Array>())
                 : v8::Object::New(v8::Isolate::GetCurrent());
    }
    Remember(original, copy);
    for (v8::Local<v8::Name> name : PropertyNames(worlds_.user, original)) {
      v8::Local<v8::Value> item;
      v8::Local<v8::Value> error;
      // A property whose getter throws is left out.
      if (!Try(worlds_.user, &error, [&] {
            return original->Get(worlds_.user, name).ToLocal(&item);
          })) {
        continue;
      }
      item = Copy(item, levels - 1);
      v8::Context::Scope scope(worlds_.api);
      std::ignore = copy->CreateDataProperty(worlds_.api, name, item);
    }
    return copy;
  }

  // The copy goes back to the user script as the original.
  void Remember(v8::Local<v8::Object> original, v8::Local<v8::Object> copy) {
    v8::Context::Scope scope(worlds_.api);
    std::ignore = copies_->Set(worlds_.api, original, copy);
    SetPrivateObject(worlds_.api, copy, kLinkKey, LinkValue(worlds_, original));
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
  {
    v8::Context::Scope scope(worlds.api);
    console::AddMessage(
        GetScriptContextFromV8Context(worlds.api),
        blink::mojom::ConsoleMessageLevel::kError,
        base::StrCat(
            {kError, ": ",
             gin::V8ToString(
                 isolate,
                 v8::Exception::CreateMessage(isolate, error)->Get())}));
  }
  v8::Context::Scope scope(worlds.user);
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
  v8::Context::Scope scope(worlds.user);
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
  v8::Context::Scope scope(link.worlds.user);
  std::ignore = resolve ? resolver->Resolve(link.worlds.user, value)
                        : resolver->Reject(link.worlds.user, value);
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
  if (!Try(worlds.api, &error, [&] {
        return link.original.As<v8::Function>()
            ->Call(worlds.api, v8::Undefined(isolate),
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
    if (!v8::Promise::Resolver::New(worlds.user).ToLocal(&resolver)) {
      return;
    }
    Try(worlds.api, &error, [&] {
      v8::Local<v8::Value> data = LinkValue(worlds, resolver);
      return !result.As<v8::Promise>()
                  ->Then(worlds.api,
                         NewFunction(worlds.api, &SettleForUser<true>, data),
                         NewFunction(worlds.api, &SettleForUser<false>, data))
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
    v8::Context::Scope scope(worlds.user);
    return NewFunction(worlds.user, &CallApi, LinkValue(worlds, source));
  }
  const std::string class_name = ClassName(worlds.api, source);
  if (class_name == "Object") {
    v8::Context::Scope scope(worlds.user);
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
    v8::Context::Scope scope(worlds.user);
    array = NewArrayLike(worlds.user, source.As<v8::Array>());
  }
  for (v8::Local<v8::Name> name : PropertyNames(worlds.api, source)) {
    v8::Local<v8::Value> item;
    v8::Local<v8::Value> thrown;
    if (!Try(worlds.api, &thrown,
             [&] { return source->Get(worlds.api, name).ToLocal(&item); })) {
      continue;
    }
    v8::Local<v8::Value> user_item;
    if (!Export(worlds, item, error, levels - 1).ToLocal(&user_item)) {
      *error = base::StrCat({"Error accessing disallowed element at index \"",
                             gin::V8ToString(isolate, name), "\""});
      return v8::MaybeLocal<v8::Value>();
    }
    v8::Context::Scope scope(worlds.user);
    std::ignore = array->CreateDataProperty(worlds.user, name, user_item);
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
      link.worlds.user,
      base::StrCat({"Error accessing disallowed property \"",
                    gin::V8ToString(v8::Isolate::GetCurrent(), name), "\""}));
}

// Exports the properties of the api_script's `source` to the user script's
// object `target`.
void ExportProperties(const Worlds& worlds,
                      v8::Local<v8::Object> source,
                      v8::Local<v8::Object> target) {
  for (v8::Local<v8::Name> name : PropertyNames(worlds.api, source)) {
    v8::Local<v8::Value> value;
    v8::Local<v8::Value> error;
    if (!Try(worlds.api, &error,
             [&] { return source->Get(worlds.api, name).ToLocal(&value); })) {
      continue;
    }
    Try(worlds.user, &error, [&] {
      v8::Local<v8::Value> user_value;
      if (ToUser(worlds, value).ToLocal(&user_value)) {
        return target->CreateDataProperty(worlds.user, name, user_value)
            .IsJust();
      }
      return target
          ->SetLazyDataProperty(worlds.user, name, &ExportedProperty,
                                LinkValue(worlds, value))
          .IsJust();
    });
  }
}

// defineGlobals(sourceObject)
void DefineGlobals(const CallInfo& info) {
  Worlds worlds = ReadLink(info.DataV2().As<v8::Value>()).worlds;
  if (!info[0]->IsObject() ||
      ClassName(worlds.api, info[0].As<v8::Object>()) != "Object") {
    // Firefox's message.
    ThrowError(worlds.api, "Invalid sourceObject type, plain object expected.");
    return;
  }
  ExportProperties(worlds, info[0].As<v8::Object>(), worlds.user->Global());
}

// export(value)
void ExportValue(const CallInfo& info) {
  Worlds worlds = ReadLink(info.DataV2().As<v8::Value>()).worlds;
  v8::Local<v8::Value> value;
  if (ToUser(worlds, info[0]).ToLocal(&value)) {
    info.GetReturnValue().Set(info[0]);
    return;
  }
  std::string error;
  if (!Export(worlds, info[0], &error).ToLocal(&value)) {
    ThrowError(worlds.api, error);
    return;
  }
  info.GetReturnValue().Set(View(worlds, value.As<v8::Object>()));
}

}  // namespace

v8::Local<v8::Object> CreateFirefoxUserScriptObject(v8::Local<v8::Context> api,
                                                    v8::Local<v8::Context> user,
                                                    std::string_view metadata) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::MicrotasksScope microtasks(api, v8::MicrotasksScope::kDoNotRunMicrotasks);
  Worlds worlds = {.api = api, .user = user};
  {
    v8::Context::Scope scope(user);
    worlds.anchor = v8::Object::New(isolate);
  }
  v8::Context::Scope scope(api);
  v8::Local<v8::Object> script = v8::Object::New(isolate);
  SetPrivateObject(user, worlds.anchor, kApiKey, script);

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

}  // namespace extensions
