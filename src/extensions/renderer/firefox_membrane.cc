// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/firefox_membrane.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <tuple>

#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "extensions/renderer/console.h"
#include "extensions/renderer/get_script_context.h"
#include "extensions/renderer/script_context.h"
#include "gin/converter.h"
#include "third_party/blink/public/mojom/devtools/console_message.mojom.h"
#include "third_party/blink/public/web/web_firefox_page_objects.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-external.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-message.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-proxy.h"
#include "v8/include/v8-value.h"

namespace extensions::firefox_membrane {

namespace {

// The private keys of an anchor: an object of the viewer's context, and the
// Rules.
constexpr char kViewerKey[] = "dubnaMembraneViewer";
constexpr char kRulesKey[] = "dubnaMembraneRules";

v8::Local<v8::Private> Key(std::string_view name) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  return v8::Private::ForApi(isolate, gin::StringToSymbol(isolate, name));
}

const Rules* AnchorRules(v8::Local<v8::Context> viewed,
                         v8::Local<v8::Object> anchor) {
  return static_cast<const Rules*>(
      anchor->GetPrivate(viewed, Key(kRulesKey))
          .ToLocalChecked()
          .As<v8::External>()
          ->Value(v8::kExternalPointerTypeTagDefault));
}

// Whether the document that the original is from was there when the view was
// made and is gone now. What the page still has of such a document is a view
// that works again when the script asks the page for it, as in Firefox.
bool IsDead(const Link& view) {
  return !view.home.IsEmpty() && !blink::HasFirefoxPageFrame(view.home);
}

// Returns false, with an error thrown, if the running script may not use
// `view`.
bool CheckUse(const Link& view) {
  const Worlds& worlds = view.worlds;
  if (!worlds.rules->is_page) {
    return true;
  }
  // A page never gets a view from this code or, as far as is known, from Blink.
  // If it did, the traps would run for it in the viewer's world.
  v8::Local<v8::Context> caller =
      v8::Isolate::GetCurrent()->GetIncumbentContext();
  if (blink::IsFirefoxPageContext(caller)) {
    ThrowError(caller, "Permission denied to access object");
    return false;
  }
  if (!IsAlive(worlds.viewer) || IsDead(view)) {
    ThrowDeadObjectError(worlds.viewer);
    return false;
  }
  return true;
}

// Runs `operation` in the viewed world, and throws what it throws to the
// viewer.
bool InViewedWorld(const Worlds& worlds, base::FunctionRef<bool()> operation) {
  v8::Local<v8::Value> error;
  if (Try(worlds.viewed, &error, operation)) {
    return true;
  }
  if (!error.IsEmpty()) {
    v8::Isolate::GetCurrent()->ThrowException(
        worlds.rules->error_to_viewer(worlds, error));
  }
  return false;
}

bool ToViewedOrThrow(const Worlds& worlds,
                     v8::Local<v8::Value> value,
                     v8::Local<v8::Value>* viewed_value) {
  if (worlds.rules->to_viewed(worlds, value).ToLocal(viewed_value)) {
    return true;
  }
  // As Firefox's Xray wrappers say it.
  ThrowError(worlds.viewer,
             "Not allowed to define cross-origin object as property on "
             "[Object] or [Array] XrayWrapper");
  return false;
}

// A call of the view of a function, which is in the data.
void CallView(const CallInfo& info) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  Link link = ReadLink(info.DataV2().As<v8::Value>());
  const Worlds& worlds = link.worlds;
  if (!CheckUse(link)) {
    return;
  }
  v8::LocalVector<v8::Value> args(isolate);
  for (int i = 0; i < info.Length(); ++i) {
    v8::Local<v8::Value> arg;
    if (!worlds.rules->to_viewed(worlds, info[i]).ToLocal(&arg)) {
      // Firefox gives the viewed world an object that denies every access.
      v8::Context::Scope scope(worlds.viewed);
      arg = v8::Object::New(isolate);
    }
    args.push_back(arg);
  }
  v8::Local<v8::Value> receiver;
  if (!worlds.rules->to_viewed(worlds, info.This()).ToLocal(&receiver)) {
    receiver = v8::Undefined(isolate);
  }

  v8::Local<v8::Function> function = link.original.As<v8::Function>();
  v8::Local<v8::Value> result;
  if (InViewedWorld(worlds, [&] {
        if (!info.IsConstructCall()) {
          return function
              ->Call(worlds.viewed, receiver, static_cast<int>(args.size()),
                     args.data())
              .ToLocal(&result);
        }
        v8::Local<v8::Object> instance;
        if (!function
                 ->NewInstance(worlds.viewed, static_cast<int>(args.size()),
                               args.data())
                 .ToLocal(&instance)) {
          return false;
        }
        result = instance;
        return true;
      })) {
    info.GetReturnValue().Set(worlds.rules->to_viewer(worlds, result));
  }
}

// A property descriptor's fields. One that the descriptor lacks is empty.
struct DescriptorFields {
  v8::Local<v8::Value> value;
  v8::Local<v8::Value> get;
  v8::Local<v8::Value> set;
  v8::Local<v8::Value> writable;
  v8::Local<v8::Value> enumerable;
  v8::Local<v8::Value> configurable;
};

// `descriptor` is one that V8 made, with data properties only.
DescriptorFields ReadDescriptor(v8::Local<v8::Context> context,
                                v8::Local<v8::Object> descriptor) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  auto field = [&](const char* name) {
    v8::Local<v8::String> key = gin::StringToSymbol(isolate, name);
    v8::Local<v8::Value> value;
    if (descriptor->HasOwnProperty(context, key).FromMaybe(false)) {
      std::ignore = descriptor->Get(context, key).ToLocal(&value);
    }
    return value;
  };
  return {.value = field("value"),
          .get = field("get"),
          .set = field("set"),
          .writable = field("writable"),
          .enumerable = field("enumerable"),
          .configurable = field("configurable")};
}

std::unique_ptr<v8::PropertyDescriptor> MakeDescriptor(
    const DescriptorFields& fields) {
  std::unique_ptr<v8::PropertyDescriptor> descriptor;
  if (!fields.get.IsEmpty() || !fields.set.IsEmpty()) {
    descriptor =
        std::make_unique<v8::PropertyDescriptor>(fields.get, fields.set);
  } else if (!fields.writable.IsEmpty()) {
    descriptor = std::make_unique<v8::PropertyDescriptor>(
        fields.value, fields.writable->IsTrue());
  } else {
    descriptor = std::make_unique<v8::PropertyDescriptor>(fields.value);
  }
  if (!fields.enumerable.IsEmpty()) {
    descriptor->set_enumerable(fields.enumerable->IsTrue());
  }
  if (!fields.configurable.IsEmpty()) {
    descriptor->set_configurable(fields.configurable->IsTrue());
  }
  return descriptor;
}

// The viewer's descriptor object for `source`, the viewed world's.
v8::Local<v8::Object> DescriptorToViewer(const Worlds& worlds,
                                         v8::Local<v8::Object> source) {
  v8::Local<v8::Object> descriptor;
  {
    v8::Context::Scope scope(worlds.viewer);
    descriptor = v8::Object::New(v8::Isolate::GetCurrent());
  }
  for (v8::Local<v8::Name> name : PropertyNames(worlds.viewed, source)) {
    v8::Local<v8::Value> field;
    if (InViewedWorld(worlds, [&] {
          return source->Get(worlds.viewed, name).ToLocal(&field);
        })) {
      std::ignore = descriptor->CreateDataProperty(
          worlds.viewer, name, worlds.rules->to_viewer(worlds, field));
    }
  }
  return descriptor;
}

// The views' Proxy traps, whose first argument is the Proxy's target.

// Whether the target has `key` as a property that can't go, as a constructor
// has "prototype" and an array "length". A Proxy has to report such a property
// as what it is.
bool IsFixed(const CallInfo& info,
             v8::Local<v8::Value> key,
             int attributes = v8::DontDelete) {
  v8::Local<v8::Context> context =
      v8::Isolate::GetCurrent()->GetCurrentContext();
  v8::Local<v8::Object> target = info[0].As<v8::Object>();
  return target->HasOwnProperty(context, key.As<v8::Name>()).FromMaybe(false) &&
         (target->GetPropertyAttributes(context, key).FromMaybe(v8::None) &
          attributes) == attributes;
}

// The view whose trap runs, or nullopt with an error thrown if the caller may
// not use it.
std::optional<Link> ViewLink(const CallInfo& info) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Local<v8::Context> context = isolate->GetCurrentContext();
  Link link =
      ReadLink(GetPrivateObject(context, info[0].As<v8::Object>(), kLinkKey));
  if (!CheckUse(link)) {
    return std::nullopt;
  }
  return link;
}

// The value of the target's property `key`.
v8::Local<v8::Value> FixedValue(const CallInfo& info,
                                v8::Local<v8::Value> key) {
  v8::Local<v8::Value> value;
  std::ignore = info[0]
                    .As<v8::Object>()
                    ->Get(v8::Isolate::GetCurrent()->GetCurrentContext(), key)
                    .ToLocal(&value);
  return value;
}

// Whether `object` is an array of bytes and `key` a number to it, in any form.
bool IsByteIndex(v8::Local<v8::Context> context,
                 v8::Local<v8::Object> object,
                 v8::Local<v8::Name> key) {
  if (!object->IsTypedArray() || !key->IsString()) {
    return false;
  }
  v8::Local<v8::Number> number;
  v8::Local<v8::String> name;
  return key->StrictEquals(
             gin::StringToV8(v8::Isolate::GetCurrent(), "-0")) ||
         (key->ToNumber(context).ToLocal(&number) &&
          number->ToString(context).ToLocal(&name) && key->StrictEquals(name));
}

// Reflect.set(object, key, value, receiver). v8::Object::Set() doesn't say
// whether it did. Given another receiver it writes a new property there without
// a look at it, which breaks a receiver that is a Proxy or has the property.
v8::Maybe<bool> WriteProperty(v8::Local<v8::Context> context,
                              v8::Local<v8::Object> object,
                              v8::Local<v8::Name> key,
                              v8::Local<v8::Value> value,
                              v8::Local<v8::Object> receiver) {
  bool is_new = true;
  for (v8::Local<v8::Value> holder = object; holder->IsObject();
       holder = holder.As<v8::Object>()->GetPrototype()) {
    v8::Local<v8::Object> owner = holder.As<v8::Object>();
    // Only the one write may reach the traps of a page's Proxy.
    if (owner->IsProxy()) {
      return owner->Set(context, key, value, receiver);
    }
    v8::Local<v8::Value> found;
    if (!owner->GetOwnPropertyDescriptor(context, key).ToLocal(&found)) {
      return v8::Nothing<bool>();
    }
    if (!found->IsObject()) {
      // Such an array takes a write beyond its end for done.
      if (IsByteIndex(context, owner, key)) {
        return v8::Just(true);
      }
      // A window of another origin has no prototype to this page. V8's function
      // doesn't ask.
      if (!blink::FirefoxPageMayUse(context, owner)) {
        break;
      }
      continue;
    }
    DescriptorFields fields = ReadDescriptor(context, found.As<v8::Object>());
    if (fields.writable.IsEmpty()) {
      if (fields.set.IsEmpty() || !fields.set->IsFunction()) {
        return v8::Just(false);
      }
      return fields.set.As<v8::Function>()
                     ->Call(context, receiver, 1, &value)
                     .IsEmpty()
                 ? v8::Nothing<bool>()
                 : v8::Just(true);
    }
    if (!fields.writable->IsTrue()) {
      return v8::Just(false);
    }
    is_new = owner != object;
    break;
  }

  if (receiver == object) {
    const v8::Maybe<bool> set = object->Set(context, key, value);
    // An object may take no new properties.
    return set.IsJust() && is_new ? object->HasOwnProperty(context, key) : set;
  }
  v8::Local<v8::Value> own;
  if (!receiver->GetOwnPropertyDescriptor(context, key).ToLocal(&own)) {
    return v8::Nothing<bool>();
  }
  if (!own->IsObject()) {
    return receiver->CreateDataProperty(context, key, value);
  }
  DescriptorFields fields = ReadDescriptor(context, own.As<v8::Object>());
  if (fields.writable.IsEmpty() || !fields.writable->IsTrue()) {
    return v8::Just(false);
  }
  v8::PropertyDescriptor descriptor(value);
  return receiver->DefineProperty(context, key, descriptor);
}

// The viewed world's object for a trap's `receiver`, which is the view itself
// or an object that inherits from it. As in Firefox, a page's getter or setter
// gets nothing that it can use for an object of the viewer's own.
v8::Local<v8::Object> ViewedReceiver(const Link& view,
                                     v8::Local<v8::Value> receiver) {
  v8::Local<v8::Value> viewed;
  return view.worlds.rules->is_page &&
                 view.worlds.rules->to_viewed(view.worlds, receiver)
                     .ToLocal(&viewed) &&
                 viewed->IsObject()
             ? viewed.As<v8::Object>()
             : view.original;
}

// Whether `key` is Firefox's `wrappedJSObject`. Every wrapper has it there,
// whatever the other world has under that name.
bool IsUnwrap(v8::Local<v8::Value> key) {
  return key->IsString() &&
         key.As<v8::String>()->StringEquals(
             gin::StringToSymbol(v8::Isolate::GetCurrent(), "wrappedJSObject"));
}

void GetTrap(const CallInfo& info) {
  std::optional<Link> view = ViewLink(info);
  if (!view) {
    return;
  }
  const Worlds& worlds = view->worlds;
  if (IsUnwrap(info[1])) {
    info.GetReturnValue().Set(View(Waive(worlds), view->original));
    return;
  }
  // V8 throws if a trap gives another value than such a property's.
  if (IsFixed(info, info[1], v8::DontDelete | v8::ReadOnly)) {
    info.GetReturnValue().Set(FixedValue(info, info[1]));
    return;
  }
  v8::Local<v8::Object> receiver = ViewedReceiver(*view, info[2]);
  v8::Local<v8::Value> value;
  if (InViewedWorld(worlds, [&] {
        return view->original->Get(worlds.viewed, info[1], receiver)
            .ToLocal(&value);
      })) {
    info.GetReturnValue().Set(worlds.rules->to_viewer(worlds, value));
  }
}

void SetTrap(const CallInfo& info) {
  std::optional<Link> view = ViewLink(info);
  if (!view) {
    return;
  }
  const Worlds& worlds = view->worlds;
  v8::Local<v8::Object> original = view->original;
  v8::Local<v8::Name> key = info[1].As<v8::Name>();
  // V8 throws if a trap says it set a property that is fixed as it is.
  if (IsFixed(info, key, v8::DontDelete | v8::ReadOnly)) {
    info.GetReturnValue().Set(false);
    return;
  }
  v8::Local<v8::Object> receiver = ViewedReceiver(*view, info[3]);
  v8::Local<v8::Value> value;
  bool set = false;
  if (ToViewedOrThrow(worlds, info[2], &value) && InViewedWorld(worlds, [&] {
        // Of another origin's window, the page may set only the location.
        return (worlds.rules->is_page &&
                        blink::FirefoxPageMayUse(worlds.viewed, original)
                    ? WriteProperty(worlds.viewed, original, key, value,
                                    receiver)
                    : original->Set(worlds.viewed, key, value))
            .To(&set);
      })) {
    info.GetReturnValue().Set(set);
  }
}

void HasTrap(const CallInfo& info) {
  std::optional<Link> view = ViewLink(info);
  if (!view) {
    return;
  }
  const Worlds& worlds = view->worlds;
  bool has = false;
  if (IsUnwrap(info[1])) {
    info.GetReturnValue().Set(true);
  } else if (InViewedWorld(worlds, [&] {
               return view->original->Has(worlds.viewed, info[1]).To(&has);
             })) {
    info.GetReturnValue().Set(has || IsFixed(info, info[1]));
  }
}

void DeletePropertyTrap(const CallInfo& info) {
  std::optional<Link> view = ViewLink(info);
  if (!view) {
    return;
  }
  if (IsFixed(info, info[1])) {
    info.GetReturnValue().Set(false);
    return;
  }
  const Worlds& worlds = view->worlds;
  bool deleted = false;
  if (InViewedWorld(worlds, [&] {
        return view->original->Delete(worlds.viewed, info[1]).To(&deleted);
      })) {
    info.GetReturnValue().Set(deleted);
  }
}

void OwnKeysTrap(const CallInfo& info) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  std::optional<Link> view = ViewLink(info);
  if (!view) {
    return;
  }
  const Worlds& worlds = view->worlds;
  v8::LocalVector<v8::Value> names(isolate);
  if (InViewedWorld(worlds, [&] {
        v8::Local<v8::Array> list;
        if (!view->original
                 ->GetOwnPropertyNames(worlds.viewed, v8::ALL_PROPERTIES,
                                       v8::KeyConversionMode::kConvertToString)
                 .ToLocal(&list)) {
          return false;
        }
        for (uint32_t i = 0; i < list->Length(); ++i) {
          names.push_back(list->Get(worlds.viewed, i).ToLocalChecked());
        }
        return true;
      })) {
    // V8 throws if the list lacks a fixed property of the target: a bound
    // function is a constructor without a prototype, and a page's Proxy of an
    // array may leave the length out.
    for (const char* fixed : {"prototype", "length"}) {
      v8::Local<v8::Value> name = gin::StringToSymbol(isolate, fixed);
      if (IsFixed(info, name) && !std::ranges::contains(names, name)) {
        names.push_back(name);
      }
    }
    info.GetReturnValue().Set(
        v8::Array::New(isolate, names.data(), names.size()));
  }
}

// Whether a property that can't be configured in the page's object stays as it
// is. A Proxy's may change, and a window has another object's after it loaded
// another document.
bool StaysFixed(const Link& view) {
  return view.worlds.rules->is_page && !view.original->IsProxy() &&
         !view.original->IsApiWrapper();
}

// Gives the Proxy's target the property `key` with `fields`, the original's, if
// it can't be configured. Without it the Proxy may not say so.
void FixInTarget(const CallInfo& info,
                 const Worlds& worlds,
                 v8::Local<v8::Name> key,
                 const DescriptorFields& fields) {
  if (!fields.configurable.IsEmpty() && fields.configurable->IsFalse()) {
    std::ignore = info[0].As<v8::Object>()->DefineProperty(
        worlds.viewer, key, *MakeDescriptor(fields));
  }
}

void GetOwnPropertyDescriptorTrap(const CallInfo& info) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  std::optional<Link> view = ViewLink(info);
  if (!view) {
    return;
  }
  const Worlds& worlds = view->worlds;
  v8::Local<v8::Name> key = info[1].As<v8::Name>();
  v8::Local<v8::Value> source;
  if (!InViewedWorld(worlds, [&] {
        return view->original->GetOwnPropertyDescriptor(worlds.viewed, key)
            .ToLocal(&source);
      })) {
    return;
  }
  v8::Local<v8::Object> descriptor;
  if (source->IsObject()) {
    descriptor = DescriptorToViewer(worlds, source.As<v8::Object>());
    // One that was writable may have been made read-only since.
    if (StaysFixed(*view) &&
        !IsFixed(info, key, v8::DontDelete | v8::ReadOnly)) {
      FixInTarget(info, worlds, key, ReadDescriptor(worlds.viewer, descriptor));
    }
  }

  v8::Local<v8::Value> own;
  if (IsFixed(info, key) &&
      info[0]
          .As<v8::Object>()
          ->GetOwnPropertyDescriptor(worlds.viewer, key)
          .ToLocal(&own) &&
      own->IsObject()) {
    // A Proxy has to describe a property that is fixed in its target as the
    // target's. Only the value may differ, if it may change.
    if (!descriptor.IsEmpty()) {
      v8::Local<v8::Value> value =
          ReadDescriptor(worlds.viewer, descriptor).value;
      v8::Local<v8::Value> writable =
          ReadDescriptor(worlds.viewer, own.As<v8::Object>()).writable;
      if (!value.IsEmpty() && !writable.IsEmpty() && writable->IsTrue()) {
        std::ignore = own.As<v8::Object>()->CreateDataProperty(
            worlds.viewer, gin::StringToSymbol(isolate, "value"), value);
      }
    }
    info.GetReturnValue().Set(own);
    return;
  }
  if (descriptor.IsEmpty()) {
    return;
  }
  // A Proxy may not call a property fixed that its target doesn't have.
  std::ignore = descriptor->CreateDataProperty(
      worlds.viewer, gin::StringToSymbol(isolate, "configurable"),
      v8::True(isolate));
  info.GetReturnValue().Set(descriptor);
}

void DefinePropertyTrap(const CallInfo& info) {
  std::optional<Link> view = ViewLink(info);
  if (!view) {
    return;
  }
  const Worlds& worlds = view->worlds;
  v8::Local<v8::Name> key = info[1].As<v8::Name>();
  // V8 makes this object from the caller's descriptor, with its fields only.
  DescriptorFields fields =
      ReadDescriptor(worlds.viewer, info[2].As<v8::Object>());
  const v8::Local<v8::Value> given_value = fields.value;
  for (v8::Local<v8::Value>* part : {&fields.value, &fields.get, &fields.set}) {
    if (!part->IsEmpty() && !ToViewedOrThrow(worlds, *part, part)) {
      return;
    }
  }
  std::unique_ptr<v8::PropertyDescriptor> descriptor = MakeDescriptor(fields);
  bool defined = false;
  if (!InViewedWorld(worlds, [&] {
        return view->original->DefineProperty(worlds.viewed, key, *descriptor)
            .To(&defined);
      })) {
    return;
  }
  // V8 throws if a trap says it fixed a property that the target doesn't have
  // as a fixed one.
  const bool must_fix =
      !fields.configurable.IsEmpty() && fields.configurable->IsFalse();
  v8::Local<v8::Value> source;
  if (defined && (must_fix || StaysFixed(*view))) {
    if (!InViewedWorld(worlds, [&] {
          return view->original->GetOwnPropertyDescriptor(worlds.viewed, key)
              .ToLocal(&source);
        })) {
      return;
    }
    if (source->IsObject()) {
      DescriptorFields own =
          ReadDescriptor(worlds.viewer,
                         DescriptorToViewer(worlds, source.As<v8::Object>()));
      // The viewer's object for the value may be another one each time.
      if (!given_value.IsEmpty() && !own.value.IsEmpty()) {
        own.value = given_value;
      }
      FixInTarget(info, worlds, key, own);
    }
  }
  info.GetReturnValue().Set(defined);
}

bool ThrowTypeError(std::string_view message) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  isolate->ThrowException(
      v8::Exception::TypeError(gin::StringToV8(isolate, message)));
  return false;
}

// Object.getPrototypeOf(object) in the page's `context`, which is entered.
// v8::Object::GetPrototype() isn't that: it asks neither whether the page may
// know nor a Proxy's trap. Returns false with the page's error thrown.
bool PagePrototype(v8::Local<v8::Context> context,
                   v8::Local<v8::Object> object,
                   v8::Local<v8::Value>* prototype) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  while (object->IsProxy()) {
    v8::Local<v8::Value> handler = object.As<v8::Proxy>()->GetHandler();
    v8::Local<v8::Value> target = object.As<v8::Proxy>()->GetTarget();
    if (!handler->IsObject() || !target->IsObject()) {
      return ThrowTypeError("The Proxy has been revoked");
    }
    v8::Local<v8::Value> trap;
    if (!handler.As<v8::Object>()
             ->Get(context, gin::StringToSymbol(isolate, "getPrototypeOf"))
             .ToLocal(&trap)) {
      return false;
    }
    if (trap->IsNullOrUndefined()) {
      object = target.As<v8::Object>();
      continue;
    }
    if (!trap->IsFunction()) {
      return ThrowTypeError("The Proxy's getPrototypeOf is not a function");
    }
    if (!trap.As<v8::Function>()
             ->Call(context, handler, 1, &target)
             .ToLocal(prototype)) {
      return false;
    }
    return (*prototype)->IsObject() || (*prototype)->IsNull() ||
           ThrowTypeError("The Proxy's getPrototypeOf returned no object");
  }
  if (blink::FirefoxPageMayUse(context, object)) {
    *prototype = object->GetPrototype();
  } else {
    *prototype = v8::Null(isolate);
  }
  return true;
}

void GetPrototypeOfTrap(const CallInfo& info) {
  std::optional<Link> view = ViewLink(info);
  if (!view) {
    return;
  }
  const Worlds& worlds = view->worlds;
  v8::Local<v8::Value> prototype;
  if (InViewedWorld(worlds, [&] {
        return PagePrototype(worlds.viewed, view->original, &prototype);
      })) {
    info.GetReturnValue().Set(worlds.rules->to_viewer(worlds, prototype));
  }
}

void SetPrototypeOfTrap(const CallInfo& info) {
  std::optional<Link> view = ViewLink(info);
  if (!view) {
    return;
  }
  const Worlds& worlds = view->worlds;
  v8::Local<v8::Value> prototype;
  if (!ToViewedOrThrow(worlds, info[1], &prototype)) {
    return;
  }
  v8::Context::Scope scope(worlds.viewed);
  // V8 ends the process if the page may not ask. To such a page the prototype
  // is null.
  const bool may_use =
      blink::FirefoxPageMayUse(worlds.viewed, view->original);
  info.GetReturnValue().Set(
      may_use ? view->original->SetPrototype(worlds.viewed, prototype)
                    .FromMaybe(false)
              : prototype->IsNull());
}

// The original can't be made fixed through a view: V8 would want the target to
// be a copy of it.
void PreventExtensionsTrap(const CallInfo& info) {
  info.GetReturnValue().Set(false);
}

struct Trap {
  const char* name;
  v8::FunctionCallback callback;
};

constexpr Trap kTraps[] = {
    {"get", &GetTrap},
    {"set", &SetTrap},
    {"has", &HasTrap},
    {"deleteProperty", &DeletePropertyTrap},
    {"ownKeys", &OwnKeysTrap},
    {"getOwnPropertyDescriptor", &GetOwnPropertyDescriptorTrap},
    {"defineProperty", &DefinePropertyTrap},
};

constexpr Trap kPageTraps[] = {
    {"getPrototypeOf", &GetPrototypeOfTrap},
    {"setPrototypeOf", &SetPrototypeOfTrap},
    {"preventExtensions", &PreventExtensionsTrap},
};

// The handler of every view by `worlds`' rules in the viewer context.
v8::Local<v8::Object> Traps(const Worlds& worlds) {
  v8::Local<v8::Context> viewer = worlds.viewer;
  v8::Local<v8::Object> traps =
      GetPrivateObject(viewer, viewer->Global(), worlds.rules->traps_key);
  if (!traps.IsEmpty()) {
    return traps;
  }
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Context::Scope scope(viewer);
  // Without a prototype, where a script could add a trap.
  traps = v8::Object::New(isolate, v8::Null(isolate), nullptr, nullptr, 0);
  auto add = [&](const Trap& trap) {
    std::ignore = traps->CreateDataProperty(
        viewer, gin::StringToSymbol(isolate, trap.name),
        NewFunction(viewer, trap.callback, v8::Undefined(isolate)));
  };
  for (const Trap& trap : kTraps) {
    add(trap);
  }
  if (worlds.rules->is_page) {
    for (const Trap& trap : kPageTraps) {
      add(trap);
    }
  }
  SetPrivateObject(viewer, viewer->Global(), worlds.rules->traps_key, traps);
  return traps;
}

}  // namespace

Worlds Connect(v8::Local<v8::Context> viewer,
               v8::Local<v8::Context> viewed,
               const Rules& rules) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  Worlds worlds = {.viewer = viewer, .viewed = viewed, .rules = &rules};
  v8::Local<v8::Object> viewer_object;
  {
    v8::Context::Scope scope(viewer);
    viewer_object = v8::Object::New(isolate);
  }
  v8::Context::Scope scope(viewed);
  worlds.anchor = v8::Object::New(isolate);
  SetPrivateObject(viewed, worlds.anchor, kViewerKey, viewer_object);
  SetPrivateObject(viewed, worlds.anchor, kRulesKey,
                   v8::External::New(isolate, const_cast<Rules*>(&rules),
                                     v8::kExternalPointerTypeTagDefault));
  return worlds;
}

Worlds Waive(const Worlds& worlds) {
  Worlds waived = worlds;
  if (worlds.rules->waived) {
    waived.rules = worlds.rules->waived;
  }
  return waived;
}

v8::Local<v8::Value> LinkValue(const Worlds& worlds,
                               v8::Local<v8::Value> original,
                               v8::Local<v8::Object> home) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  // The anchor has the first rules only.
  const bool is_waived =
      worlds.rules != AnchorRules(worlds.viewed, worlds.anchor);
  v8::Local<v8::Value> parts[] = {
      original, worlds.anchor, v8::Boolean::New(isolate, is_waived),
      home.IsEmpty() ? v8::Local<v8::Value>(v8::Undefined(isolate)) : home};
  return v8::Array::New(isolate, parts, std::size(parts));
}

Link ReadLink(v8::Local<v8::Value> value) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Local<v8::Context> current = isolate->GetCurrentContext();
  v8::Local<v8::Array> parts = value.As<v8::Array>();
  Link link;
  link.original = parts->Get(current, 0).ToLocalChecked().As<v8::Object>();
  Worlds& worlds = link.worlds;
  worlds.anchor = parts->Get(current, 1).ToLocalChecked().As<v8::Object>();
  worlds.viewed = worlds.anchor->GetCreationContextChecked(isolate);
  worlds.viewer = worlds.anchor->GetPrivate(worlds.viewed, Key(kViewerKey))
                      .ToLocalChecked()
                      .As<v8::Object>()
                      ->GetCreationContextChecked(isolate);
  worlds.rules = AnchorRules(worlds.viewed, worlds.anchor);
  if (parts->Get(current, 2).ToLocalChecked()->IsTrue()) {
    worlds.rules = worlds.rules->waived;
  }
  if (v8::Local<v8::Value> home = parts->Get(current, 3).ToLocalChecked();
      home->IsObject()) {
    link.home = home.As<v8::Object>();
  }
  return link;
}

v8::Local<v8::Object> GetPrivateObject(v8::Local<v8::Context> context,
                                       v8::Local<v8::Object> object,
                                       std::string_view key) {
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
                      std::string_view key,
                      v8::Local<v8::Value> value) {
  v8::Context::Scope scope(context);
  v8::TryCatch try_catch(v8::Isolate::GetCurrent());
  std::ignore = object->SetPrivate(context, Key(key), value);
}

bool IsAlive(v8::Local<v8::Context> viewer) {
  ScriptContext* script_context = GetScriptContextFromV8Context(viewer);
  return script_context && script_context->is_valid();
}

v8::Local<v8::Object> GetPaired(const Worlds& worlds,
                                v8::Local<v8::Context> context,
                                v8::Local<v8::Object> object,
                                std::string_view key) {
  v8::Local<v8::Object> list = GetPrivateObject(context, object, key);
  if (list.IsEmpty()) {
    return v8::Local<v8::Object>();
  }
  for (uint32_t i = 0; i < list.As<v8::Array>()->Length(); ++i) {
    Link link = ReadLink(list->Get(context, i).ToLocalChecked());
    if (link.worlds.anchor == worlds.anchor) {
      return link.original;
    }
  }
  return v8::Local<v8::Object>();
}

void AddPaired(const Worlds& worlds,
               v8::Local<v8::Context> context,
               v8::Local<v8::Object> object,
               std::string_view key,
               v8::Local<v8::Object> value) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Context::Scope scope(context);
  v8::LocalVector<v8::Value> links(isolate);
  links.push_back(LinkValue(worlds, value));
  v8::Local<v8::Object> list = GetPrivateObject(context, object, key);
  for (uint32_t i = 0; !list.IsEmpty() && i < list.As<v8::Array>()->Length();
       ++i) {
    v8::Local<v8::Value> link = list->Get(context, i).ToLocalChecked();
    const Worlds other = ReadLink(link).worlds;
    if (other.anchor != worlds.anchor && IsAlive(other.viewer)) {
      links.push_back(link);
    }
  }
  SetPrivateObject(context, object, key,
                   v8::Array::New(isolate, links.data(), links.size()));
}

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

v8::Local<v8::Function> NewFunction(v8::Local<v8::Context> context,
                                    v8::FunctionCallback callback,
                                    v8::Local<v8::Value> data,
                                    v8::ConstructorBehavior behavior) {
  return v8::Function::New(context, callback, data, 0, behavior)
      .ToLocalChecked();
}

void ThrowError(v8::Local<v8::Context> context, std::string_view message) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Context::Scope scope(context);
  isolate->ThrowException(
      v8::Exception::Error(gin::StringToV8(isolate, message)));
}

v8::Local<v8::Value> NewDeadObjectError(v8::Local<v8::Context> context) {
  v8::Context::Scope scope(context);
  return v8::Exception::TypeError(gin::StringToV8(
      v8::Isolate::GetCurrent(), "can't access dead object"));
}

void ThrowDeadObjectError(v8::Local<v8::Context> context) {
  v8::Context::Scope scope(context);
  v8::Isolate::GetCurrent()->ThrowException(NewDeadObjectError(context));
}

bool IsArray(v8::Local<v8::Value> value) {
  while (value->IsProxy()) {
    value = value.As<v8::Proxy>()->GetTarget();
  }
  return value->IsArray();
}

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

v8::Local<v8::Object> NewArrayLike(v8::Local<v8::Context> context,
                                   v8::Local<v8::Array> source) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Local<v8::Array> array = v8::Array::New(isolate);
  std::ignore =
      array->Set(context, gin::StringToSymbol(isolate, "length"),
                 v8::Integer::NewFromUnsigned(isolate, source->Length()));
  return array;
}

void ReportError(const Worlds& worlds,
                 std::string_view text,
                 v8::Local<v8::Value> error) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Context::Scope scope(worlds.viewer);
  console::AddMessage(
      GetScriptContextFromV8Context(worlds.viewer),
      blink::mojom::ConsoleMessageLevel::kError,
      base::StrCat(
          {text, ": ",
           gin::V8ToString(
               isolate, v8::Exception::CreateMessage(isolate, error)->Get())}));
}

v8::Local<v8::Object> KnownView(const Worlds& worlds,
                                v8::Local<v8::Object> original) {
  return GetPaired(worlds, worlds.viewed, original, worlds.rules->view_key);
}

v8::Local<v8::Object> View(const Worlds& worlds,
                           v8::Local<v8::Object> original) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  const bool is_page = worlds.rules->is_page;
  v8::Local<v8::Object> known = KnownView(worlds, original);
  if (!known.IsEmpty() &&
      !(is_page &&
        IsDead(ReadLink(GetPrivateObject(worlds.viewer, known, kLinkKey))))) {
    return known;
  }
  v8::Local<v8::Object> home;
  if (is_page) {
    v8::Local<v8::Context> context =
        blink::FirefoxPageContextOf(worlds.viewed, original);
    // The page's own document goes with the viewer.
    if (!context.IsEmpty() && context != worlds.viewed) {
      v8::Context::Scope home_scope(context);
      home = v8::Object::New(isolate);
    }
  }
  v8::Context::Scope scope(worlds.viewer);
  v8::Local<v8::Value> link = LinkValue(worlds, original, home);
  v8::Local<v8::Object> target;
  if (original->IsFunction()) {
    // Only a Proxy of a constructor is one.
    target = NewFunction(worlds.viewer, &CallView, link,
                         original->IsConstructor()
                             ? v8::ConstructorBehavior::kAllow
                             : v8::ConstructorBehavior::kThrow);
  } else if (is_page && IsArray(original)) {
    // Array.isArray() asks the target.
    target = v8::Array::New(isolate);
  } else {
    target = v8::Object::New(isolate);
  }
  SetPrivateObject(worlds.viewer, target, kLinkKey, link);
  v8::Local<v8::Proxy> view =
      v8::Proxy::New(worlds.viewer, target, Traps(worlds)).ToLocalChecked();
  SetPrivateObject(worlds.viewer, view, kLinkKey, link);
  AddPaired(worlds, worlds.viewed, original, worlds.rules->view_key, view);
  if (is_page) {
    blink::SetFirefoxPageView(worlds.viewer, view, original, worlds.anchor);
  }
  return view;
}

}  // namespace extensions::firefox_membrane
