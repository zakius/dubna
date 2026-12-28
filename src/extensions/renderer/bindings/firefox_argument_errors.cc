// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/bindings/firefox_argument_errors.h"

#include <vector>

#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "extensions/renderer/bindings/api_invocation_errors.h"
#include "extensions/renderer/bindings/firefox_schema_view.h"
#include "gin/converter.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-json.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-value.h"

namespace extensions {

namespace {

// What argument_spec.cc puts before the error of a property or an item
// (api_invocation_errors.cc's PropertyError() and IndexError()).
constexpr std::string_view kPropertyPrefix = "Error at property '";
constexpr std::string_view kPropertyEnd = "': ";
constexpr std::string_view kIndexPrefix = "Error at index ";
constexpr std::string_view kIndexEnd = ": ";

// Whether `text` is `prefix`, something, then `suffix`; that something goes
// in `middle`.
bool Between(std::string_view text,
             std::string_view prefix,
             std::string_view suffix,
             std::string_view* middle) {
  if (text.size() < prefix.size() + suffix.size() ||
      !base::StartsWith(text, prefix) || !base::EndsWith(text, suffix)) {
    return false;
  }
  *middle = text.substr(prefix.size(),
                        text.size() - prefix.size() - suffix.size());
  return true;
}

// Takes the properties and items that Chromium's `error` is at off its front,
// into `path`, and returns the error of the value there.
std::string_view TakePath(std::string_view error,
                          std::vector<std::string>* path) {
  while (true) {
    std::string_view prefix;
    std::string_view end;
    if (base::StartsWith(error, kPropertyPrefix)) {
      prefix = kPropertyPrefix;
      end = kPropertyEnd;
    } else if (base::StartsWith(error, kIndexPrefix)) {
      prefix = kIndexPrefix;
      end = kIndexEnd;
    } else {
      return error;
    }
    size_t end_at = error.find(end, prefix.size());
    if (end_at == std::string_view::npos) {
      return error;
    }
    path->emplace_back(error.substr(prefix.size(), end_at - prefix.size()));
    error = error.substr(end_at + end.size());
  }
}

// The value at `path` inside `value`, as JSON.stringify() writes it, which
// Firefox's texts quote. Empty where a step isn't an object or the value has
// no JSON. The caller catches what a getter or toJSON() throws.
std::string JsonAt(v8::Local<v8::Context> context,
                   v8::Local<v8::Value> value,
                   const std::vector<std::string>& path) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  for (const std::string& key : path) {
    if (!value->IsObject()) {
      return std::string();
    }
    if (!value.As<v8::Object>()
             ->Get(context, gin::StringToV8(isolate, key))
             .ToLocal(&value)) {
      return std::string();
    }
  }
  v8::Local<v8::String> json;
  if (!v8::JSON::Stringify(context, value).ToLocal(&json)) {
    return std::string();
  }
  return gin::V8ToString(isolate, json);
}

// Firefox's text for Chromium's `error` of the value at `path` inside `value`;
// Chromium's own text where Firefox has none to match.
std::string FirefoxValueError(std::string_view error,
                              v8::Local<v8::Context> context,
                              v8::Local<v8::Value> value,
                              const std::vector<std::string>& path) {
  std::string_view middle;
  if (Between(error, "Unexpected property: '", "'.", &middle)) {
    return base::StrCat({"Unexpected property \"", middle, "\""});
  }
  if (Between(error, "Missing required property '", "'.", &middle)) {
    return base::StrCat({"Property \"", middle, "\" is required"});
  }

  // The texts below quote the value.
  std::string json = JsonAt(context, value, path);
  if (json.empty()) {
    return std::string(error);
  }
  if (Between(error, "Value must be at least ", ".", &middle)) {
    return base::StrCat(
        {"Integer ", json, " is too small (must be at least ", middle, ")"});
  }
  if (Between(error, "Value must be at most ", ".", &middle)) {
    return base::StrCat(
        {"Integer ", json, " is too big (must be at most ", middle, ")"});
  }
  if (Between(error, "Invalid type: expected ", ".", &middle)) {
    // `middle` is "string, found number".
    std::string_view type = middle.substr(0, middle.find(','));
    return base::StrCat({"Expected ", type, " instead of ", json});
  }
  if (base::StartsWith(error, "Value must be one of ")) {
    if (path.size() == 2 && path.front() == "data_collection") {
      return base::StrCat({"Value ", json, " must either: ",
                           error.substr(std::string_view("Value must ").size())});
    }
    return base::StrCat({"Invalid enumeration value ", json});
  }
  return std::string(error);
}

}  // namespace

std::string FirefoxArgumentError(v8::Local<v8::Context> context,
                                 std::string_view name,
                                 v8::Local<v8::Value> value,
                                 std::string_view error) {
  if (!firefox_schema_view::IsFirefoxContext(context)) {
    return api_errors::ArgumentError(name, error);
  }

  std::vector<std::string> path;
  std::string_view value_error = TakePath(error, &path);
  // Reading the value again may run an add-on's getter; what it throws stays
  // here, as the call throws its own TypeError.
  v8::TryCatch try_catch(v8::Isolate::GetCurrent());
  std::string what = FirefoxValueError(value_error, context, value, path);
  if (!path.empty()) {
    what = base::StrCat(
        {"Error processing ", base::JoinString(path, "."), ": ", what});
  }
  return base::StrCat({"Type error for parameter ", name, " (", what, ")"});
}

}  // namespace extensions
