// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/bindings/firefox_cookie_partition_keys.h"

#include <tuple>

#include "extensions/renderer/bindings/firefox_schema_view.h"
#include "gin/converter.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-microtask-queue.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"

namespace extensions {

namespace {

// The object at `key` in `object`, or empty.
v8::Local<v8::Object> ObjectAt(v8::Local<v8::Context> context,
                               v8::Local<v8::Object> object,
                               const char* key) {
  v8::Local<v8::Value> value;
  if (!object->Get(context, gin::StringToSymbol(v8::Isolate::GetCurrent(), key))
           .ToLocal(&value) ||
      !value->IsObject()) {
    return v8::Local<v8::Object>();
  }
  return value.As<v8::Object>();
}

// `cookie` is a cookie, or remove()'s details of one.
void OrderKeys(v8::Local<v8::Context> context, v8::Local<v8::Object> cookie) {
  v8::Local<v8::Object> partition_key =
      ObjectAt(context, cookie, "partitionKey");
  if (partition_key.IsEmpty()) {
    return;
  }
  v8::Local<v8::String> ancestor_key =
      gin::StringToSymbol(v8::Isolate::GetCurrent(), "hasCrossSiteAncestor");
  v8::Local<v8::Value> ancestor;
  // A key that is set again goes last.
  if (partition_key->Get(context, ancestor_key).ToLocal(&ancestor) &&
      partition_key->Delete(context, ancestor_key).FromMaybe(false)) {
    std::ignore =
        partition_key->CreateDataProperty(context, ancestor_key, ancestor);
  }
}

}  // namespace

void OrderFirefoxPartitionKeys(v8::Local<v8::Context> context,
                               std::string_view name,
                               const v8::LocalVector<v8::Value>& values) {
  if (!name.starts_with("cookies.") || values.empty() || values[0].IsEmpty() ||
      !values[0]->IsObject() ||
      !firefox_schema_view::IsFirefoxContext(context)) {
    return;
  }
  // V8 wants a scope for reads that could run script, as in
  // firefox_document_ids.cc.
  v8::MicrotasksScope microtasks(v8::Isolate::GetCurrent(),
                                 context->GetMicrotaskQueue(),
                                 v8::MicrotasksScope::kDoNotRunMicrotasks);
  v8::Local<v8::Object> result = values[0].As<v8::Object>();
  if (name == "cookies.getAll") {
    v8::Local<v8::Array> cookies = result.As<v8::Array>();
    for (uint32_t i = 0; i < cookies->Length(); ++i) {
      v8::Local<v8::Value> cookie;
      if (cookies->Get(context, i).ToLocal(&cookie) && cookie->IsObject()) {
        OrderKeys(context, cookie.As<v8::Object>());
      }
    }
    return;
  }
  if (name == "cookies.onChanged") {
    result = ObjectAt(context, result, "cookie");
    if (result.IsEmpty()) {
      return;
    }
  }
  OrderKeys(context, result);
}

}  // namespace extensions
