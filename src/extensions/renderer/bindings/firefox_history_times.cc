// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/bindings/firefox_history_times.h"

#include <cmath>
#include <cstdint>
#include <string>

#include "base/containers/fixed_flat_set.h"
#include "extensions/renderer/bindings/firefox_download_times.h"
#include "extensions/renderer/bindings/firefox_schema_view.h"
#include "gin/converter.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-date.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-value.h"

namespace extensions {

namespace {

constexpr auto kMethods = base::MakeFixedFlatSet<std::string_view>(
    {"history.addUrl", "history.deleteRange", "history.search"});

constexpr auto kTimes = base::MakeFixedFlatSet<std::string_view>(
    {"endTime", "startTime", "visitTime"});

// `value` as a number when it is a Date or a string that is a time, and
// itself otherwise.
v8::Local<v8::Value> ToMilliseconds(v8::Local<v8::Context> context,
                                    v8::Local<v8::Value> value) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Local<v8::Date> date;
  if (value->IsDate()) {
    date = value.As<v8::Date>();
  } else if (value->IsString()) {
    date = ParseFirefoxTime(context, gin::V8ToString(isolate, value));
  }
  if (date.IsEmpty() || std::isnan(date->ValueOf())) {
    return value;
  }
  return v8::Number::New(isolate, date->ValueOf());
}

}  // namespace

void NormalizeFirefoxHistoryTimes(v8::Local<v8::Context> context,
                                  std::string_view method,
                                  v8::LocalVector<v8::Value>& arguments) {
  if (!kMethods.contains(method) ||
      !firefox_schema_view::IsFirefoxContext(context) || arguments.empty() ||
      !arguments[0]->IsObject()) {
    return;
  }

  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  // What a getter throws stays here; the schema reads the details again and
  // throws it from the call.
  v8::TryCatch try_catch(isolate);
  v8::Local<v8::Object> details = arguments[0].As<v8::Object>();
  v8::Local<v8::Array> keys;
  if (!details
           ->GetOwnPropertyNames(context,
                                 static_cast<v8::PropertyFilter>(
                                     v8::ONLY_ENUMERABLE | v8::SKIP_SYMBOLS),
                                 v8::KeyConversionMode::kConvertToString)
           .ToLocal(&keys)) {
    return;
  }

  // The add-on's own object stays as it is.
  v8::Local<v8::Object> copy = v8::Object::New(isolate);
  bool changed = false;
  for (uint32_t i = 0; i < keys->Length(); ++i) {
    v8::Local<v8::Value> key;
    v8::Local<v8::Value> value;
    if (!keys->Get(context, i).ToLocal(&key) ||
        !details->Get(context, key).ToLocal(&value)) {
      return;
    }
    if (kTimes.contains(gin::V8ToString(isolate, key))) {
      v8::Local<v8::Value> time = ToMilliseconds(context, value);
      changed |= time != value;
      value = time;
    }
    if (!copy->CreateDataProperty(context, key.As<v8::Name>(), value)
             .FromMaybe(false)) {
      return;
    }
  }
  if (changed) {
    arguments[0] = copy;
  }
}

}  // namespace extensions
