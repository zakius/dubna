// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/bindings/firefox_download_times.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "base/containers/fixed_flat_set.h"
#include "base/strings/pattern.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "extensions/renderer/bindings/firefox_schema_view.h"
#include "gin/converter.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-date.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-json.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-value.h"

namespace extensions {

namespace {

constexpr auto kTimes = base::MakeFixedFlatSet<std::string_view>(
    {"endedAfter", "endedBefore", "startedAfter", "startedBefore"});

// The Date of the string `text`: milliseconds, or an ISO string with a date
// at least. Empty when it is neither.
v8::Local<v8::Date> ParseTime(v8::Local<v8::Context> context,
                              const std::string& text) {
  v8::Local<v8::Value> date;
  int64_t milliseconds = 0;
  if (std::ranges::all_of(text, base::IsAsciiDigit<char>) &&
      base::StringToInt64(text, &milliseconds)) {
    if (!v8::Date::New(context, static_cast<double>(milliseconds))
             .ToLocal(&date)) {
      return v8::Local<v8::Date>();
    }
  } else if (text.empty() || !base::IsAsciiDigit(text[0]) ||
             !base::MatchPattern(text, "*-*-*") ||
             !v8::Date::Parse(
                  context, gin::StringToV8(v8::Isolate::GetCurrent(), text))
                  .ToLocal(&date) ||
             !date->IsDate()) {
    return v8::Local<v8::Date>();
  }
  return date.As<v8::Date>();
}

// Firefox's text for a string that is no time (Schemas.sys.mjs, for the type
// DownloadTime of downloads.json).
std::string TimeError(v8::Local<v8::Context> context,
                      std::string_view field,
                      std::string_view method,
                      v8::Local<v8::Value> value) {
  std::string json;
  v8::Local<v8::String> v8_json;
  if (v8::JSON::Stringify(context, value).ToLocal(&v8_json)) {
    json = gin::V8ToString(v8::Isolate::GetCurrent(), v8_json);
  }
  return base::StrCat(
      {"Type error for parameter query (Error processing ", field, ": Value ",
       json,
       " must either: match the pattern /^[1-9]\\d*$/, or must either [match "
       "the format \"date\", be an integer value, or be an object value]) for ",
       method, "."});
}

}  // namespace

std::string NormalizeFirefoxDownloadTimes(
    v8::Local<v8::Context> context,
    std::string_view method,
    v8::LocalVector<v8::Value>& arguments) {
  if ((method != "downloads.search" && method != "downloads.erase") ||
      !firefox_schema_view::IsFirefoxContext(context) || arguments.empty() ||
      !arguments[0]->IsObject()) {
    return std::string();
  }

  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  // What a getter throws stays here; the schema reads the query again and
  // throws it from the call.
  v8::TryCatch try_catch(isolate);
  v8::Local<v8::Object> query = arguments[0].As<v8::Object>();
  v8::Local<v8::Array> keys;
  if (!query
           ->GetOwnPropertyNames(context,
                                 static_cast<v8::PropertyFilter>(
                                     v8::ONLY_ENUMERABLE | v8::SKIP_SYMBOLS),
                                 v8::KeyConversionMode::kConvertToString)
           .ToLocal(&keys)) {
    return std::string();
  }

  // The add-on's own object stays as it is.
  v8::Local<v8::Object> copy = v8::Object::New(isolate);
  bool has_time = false;
  for (uint32_t i = 0; i < keys->Length(); ++i) {
    v8::Local<v8::Value> key;
    v8::Local<v8::Value> value;
    if (!keys->Get(context, i).ToLocal(&key) ||
        !query->Get(context, key).ToLocal(&value)) {
      return std::string();
    }

    std::string field = gin::V8ToString(isolate, key);
    if (kTimes.contains(field)) {
      has_time = true;
      v8::Local<v8::Date> date;
      if (value->IsString()) {
        date = ParseTime(context, gin::V8ToString(isolate, value));
        if (date.IsEmpty()) {
          return TimeError(context, field, method, value);
        }
      } else if (value->IsDate()) {
        date = value.As<v8::Date>();
      } else if (value->IsNumber()) {
        double number = value.As<v8::Number>()->Value();
        v8::Local<v8::Value> new_date;
        if (number >= 0 && number == std::floor(number) &&
            v8::Date::New(context, number).ToLocal(&new_date)) {
          date = new_date.As<v8::Date>();
        }
      }
      if (!date.IsEmpty()) {
        // No time is before or after an invalid Date, so Firefox's comparisons
        // with it leave nothing out.
        if (std::isnan(date->ValueOf())) {
          continue;
        }
        value = date->ToISOString();
      }
    }
    if (!copy->CreateDataProperty(context, key.As<v8::Name>(), value)
             .FromMaybe(false)) {
      return std::string();
    }
  }
  // The schema refuses an object of another kind, such as an array, itself.
  if (has_time) {
    arguments[0] = copy;
  }
  return std::string();
}

}  // namespace extensions
