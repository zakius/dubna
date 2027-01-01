// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/bindings/firefox_answer.h"

#include <cstdint>
#include <tuple>

#include "extensions/renderer/bindings/firefox_schema_view.h"
#include "extensions/renderer/firefox_page_objects.h"
#include "gin/converter.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"

namespace extensions {

namespace {

// An object nested deeper stays as it is, so the answer can't be cloned.
constexpr int kLevels = 500;

// `copies` maps each object that has been copied to its copy.
v8::Local<v8::Value> Copy(v8::Local<v8::Context> context,
                          v8::Local<v8::Value> value,
                          v8::Local<v8::Map> copies,
                          int levels) {
  if (!value->IsObject() || levels == 0) {
    return value;
  }
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Local<v8::Object> object = value.As<v8::Object>();
  v8::Local<v8::Value> known;
  if (copies->Get(context, object).ToLocal(&known) && known->IsObject()) {
    return known;
  }

  if (object->IsMap()) {
    v8::Local<v8::Map> copy = v8::Map::New(isolate);
    std::ignore = copies->Set(context, object, copy);
    v8::Local<v8::Array> entries = object.As<v8::Map>()->AsArray();
    for (uint32_t i = 0; i + 1 < entries->Length(); i += 2) {
      std::ignore =
          copy->Set(context,
                    Copy(context, entries->Get(context, i).ToLocalChecked(),
                         copies, levels - 1),
                    Copy(context, entries->Get(context, i + 1).ToLocalChecked(),
                         copies, levels - 1));
    }
    return copy;
  }

  v8::Local<v8::Array> names;
  if (object->IsFunction() || object->IsProxy() || object->IsPromise() ||
      object->IsSet() || object->IsApiWrapper() ||
      !IsPlainFirefoxObject(object) ||
      !object
           ->GetOwnPropertyNames(context,
                                 static_cast<v8::PropertyFilter>(
                                     v8::ONLY_ENUMERABLE | v8::SKIP_SYMBOLS),
                                 v8::KeyConversionMode::kConvertToString)
           .ToLocal(&names) ||
      // It may be an iterator, which can't be cloned.
      (names->Length() == 0 && !object->IsArray())) {
    return value;
  }
  v8::Local<v8::Object> copy = v8::Object::New(isolate);
  if (object->IsArray()) {
    copy = v8::Array::New(isolate);
  }
  std::ignore = copies->Set(context, object, copy);
  for (uint32_t i = 0; i < names->Length(); ++i) {
    v8::Local<v8::Name> name =
        names->Get(context, i).ToLocalChecked().As<v8::Name>();
    v8::Local<v8::Value> descriptor;
    v8::Local<v8::Value> property;
    // An accessor has no value.
    if (!object->GetOwnPropertyDescriptor(context, name).ToLocal(&descriptor) ||
        !descriptor->IsObject() ||
        !descriptor.As<v8::Object>()
             ->HasOwnProperty(context, gin::StringToSymbol(isolate, "value"))
             .FromMaybe(false) ||
        !descriptor.As<v8::Object>()
             ->Get(context, gin::StringToSymbol(isolate, "value"))
             .ToLocal(&property) ||
        property->IsFunction() || property->IsProxy()) {
      continue;
    }
    std::ignore = copy->CreateDataProperty(
        context, name, Copy(context, property, copies, levels - 1));
  }
  // Last: a sparse array with its length from the start gets every element
  // allocated.
  if (object->IsArray()) {
    std::ignore = copy->Set(context, gin::StringToV8(isolate, "length"),
                            v8::Integer::NewFromUnsigned(
                                isolate, object.As<v8::Array>()->Length()));
  }
  return copy;
}

}  // namespace

v8::Local<v8::Value> ClearFirefoxAnswer(v8::Local<v8::Context> context,
                                        v8::Local<v8::Value> value) {
  if (!firefox_schema_view::IsFirefoxContext(context)) {
    return v8::Local<v8::Value>();
  }
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::TryCatch try_catch(isolate);
  return Copy(context, value, v8::Map::New(isolate), kLevels);
}

}  // namespace extensions
