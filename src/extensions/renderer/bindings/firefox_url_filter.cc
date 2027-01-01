// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/bindings/firefox_url_filter.h"

#include <cstdint>
#include <optional>

#include "base/strings/strcat.h"
#include "extensions/renderer/bindings/firefox_schema_view.h"
#include "gin/converter.h"
#include "gin/dictionary.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-value.h"

namespace extensions {

namespace {

v8::MaybeLocal<v8::Object> Copy(v8::Local<v8::Context> context,
                                v8::Local<v8::Object> filter) {
  v8::Local<v8::Object> copy = v8::Object::New(v8::Isolate::GetCurrent());
  v8::Local<v8::Array> keys;
  if (!filter->GetOwnPropertyNames(context).ToLocal(&keys)) {
    return {};
  }
  for (uint32_t i = 0; i < keys->Length(); ++i) {
    v8::Local<v8::Value> key;
    v8::Local<v8::Value> value;
    if (!keys->Get(context, i).ToLocal(&key) ||
        !filter->Get(context, key).ToLocal(&value) ||
        copy->Set(context, key, value).IsNothing()) {
      return {};
    }
  }
  return copy;
}

// `filter` with the address that webNavigation has for the new tab page, or
// nothing if it doesn't name that page.
std::optional<v8::Local<v8::Object>> FilterForNewTabPage(
    v8::Local<v8::Context> context,
    v8::Local<v8::Object> filter) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  std::string url;
  v8::Local<v8::Object> copy;
  if (!gin::Dictionary(isolate, filter).Get("urlEquals", &url) ||
      url != "about:newtab" || !Copy(context, filter).ToLocal(&copy) ||
      !gin::Dictionary(isolate, copy)
           .Set("urlEquals", std::string("chrome://new-tab-page/"))) {
    return std::nullopt;
  }
  return copy;
}

// The URL filter that finds the hosts that `filter` misses for want of the dot
// before them, or nothing if there are none.
std::optional<v8::Local<v8::Object>> FilterForHostStart(
    v8::Local<v8::Context> context,
    v8::Local<v8::Object> filter) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  std::string contains;
  if (!gin::Dictionary(isolate, filter).Get("hostContains", &contains) ||
      !contains.starts_with('.')) {
    return std::nullopt;
  }
  std::string start = contains.substr(1);
  std::string prefix;
  if (gin::Dictionary(isolate, filter).Get("hostPrefix", &prefix) &&
      prefix.starts_with(start)) {
    start = prefix;
  } else if (!start.starts_with(prefix)) {
    return std::nullopt;
  }

  v8::Local<v8::Object> copy;
  if (!Copy(context, filter).ToLocal(&copy) ||
      copy->Delete(context, gin::StringToSymbol(isolate, "hostContains"))
          .IsNothing() ||
      !gin::Dictionary(isolate, copy).Set("hostPrefix", start)) {
    return std::nullopt;
  }
  return copy;
}

}  // namespace

v8::Local<v8::Object> AdaptFirefoxUrlFilter(v8::Local<v8::Context> context,
                                            std::string_view event_name,
                                            v8::Local<v8::Object> filter,
                                            std::string* error) {
  if (!event_name.starts_with("webNavigation.") ||
      !firefox_schema_view::IsFirefoxContext(context)) {
    return filter;
  }

  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Context::Scope context_scope(context);
  // Chromium's own reading of the filter then meets the same exception.
  v8::TryCatch try_catch(isolate);
  v8::LocalVector<v8::Value> url_filters(isolate);
  v8::Local<v8::Value> url;
  if (!filter->Get(context, gin::StringToSymbol(isolate, "url"))
           .ToLocal(&url) ||
      !url->IsArray()) {
    return filter;
  }
  v8::Local<v8::Array> given = url.As<v8::Array>();
  if (given->Length() == 0) {
    // Firefox's message.
    *error = base::StrCat(
        {"Type error for parameter filters (Error processing url: Array "
         "requires at least 1 items; you have 0) for ",
         event_name, "."});
    return filter;
  }
  for (uint32_t i = 0; i < given->Length(); ++i) {
    v8::Local<v8::Value> url_filter;
    if (!given->Get(context, i).ToLocal(&url_filter)) {
      return filter;
    }
    url_filters.push_back(url_filter);
    if (url_filter->IsObject()) {
      if (auto more =
              FilterForHostStart(context, url_filter.As<v8::Object>())) {
        url_filters.push_back(*more);
      }
      if (auto more =
              FilterForNewTabPage(context, url_filter.As<v8::Object>())) {
        url_filters.push_back(*more);
      }
    }
  }
  if (url_filters.size() == given->Length()) {
    return filter;
  }

  v8::Local<v8::Object> adapted = v8::Object::New(isolate);
  if (!gin::Dictionary(isolate, adapted)
           .Set("url",
                v8::Array::New(isolate, url_filters.data(), url_filters.size())
                    .As<v8::Value>())) {
    return filter;
  }
  return adapted;
}

}  // namespace extensions
