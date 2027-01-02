// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/bindings/firefox_scripting_results.h"

#include <iterator>
#include <string>
#include <tuple>

#include "base/containers/span.h"
#include "extensions/common/firefox_storage_clone.h"
#include "extensions/renderer/bindings/firefox_schema_view.h"
#include "extensions/renderer/bindings/firefox_storage_clone.h"
#include "gin/converter.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-microtask-queue.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"

namespace extensions {

namespace {

constexpr const char* kInjectionResultKeys[] = {"frameId", "documentId",
                                                "result", "error"};
constexpr const char* kContentScriptKeys[] = {"id",
                                              "allFrames",
                                              "matches",
                                              "matchOriginAsFallback",
                                              "runAt",
                                              "world",
                                              "persistAcrossSessions",
                                              "cssOrigin",
                                              "css",
                                              "excludeMatches",
                                              "js"};

// The property `key` of `object`, undefined if it has none.
v8::Local<v8::Value> ReadProperty(v8::Local<v8::Context> context,
                                  v8::Local<v8::Object> object,
                                  const char* key) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  return object->Get(context, gin::StringToSymbol(isolate, key))
      .FromMaybe(v8::Undefined(isolate).As<v8::Value>());
}

// Puts those of `keys` that `object` has in the order of `keys`.
void OrderKeys(v8::Local<v8::Context> context,
               v8::Local<v8::Object> object,
               base::span<const char* const> keys) {
  for (const char* key : keys) {
    v8::Local<v8::String> name =
        gin::StringToSymbol(v8::Isolate::GetCurrent(), key);
    v8::Local<v8::Value> value;
    // A key that is set again goes last.
    if (object->HasOwnProperty(context, name).FromMaybe(false) &&
        object->Get(context, name).ToLocal(&value) &&
        object->Delete(context, name).FromMaybe(false)) {
      std::ignore = object->CreateDataProperty(context, name, value);
    }
  }
}

// The value that a script threw, from `error`, what the browser passes on.
// Undefined if it can't be read, as the clone of a later V8.
v8::Local<v8::Value> ReadError(v8::Local<v8::Context> context,
                               v8::Local<v8::Object> error) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Local<v8::Value> value;
  v8::Local<v8::Value> clone = ReadProperty(context, error, "clone");
  if (clone->IsString()) {
    // Written in the page's process, which isn't trusted. V8 checks such bytes
    // as it reads them: a page's postMessage() to another process sends the
    // same.
    value = ReadFirefoxClone(context, gin::V8ToString(isolate, clone));
  } else {
    v8::Local<v8::Value> constructor =
        ReadProperty(context, context->Global(), "DOMException");
    v8::Local<v8::Value> args[] = {ReadProperty(context, error, "message"),
                                   ReadProperty(context, error, "name")};
    v8::Local<v8::Object> exception;
    if (constructor->IsFunction() &&
        constructor.As<v8::Function>()
            ->NewInstance(context, std::size(args), args)
            .ToLocal(&exception)) {
      value = exception;
    }
  }
  if (value.IsEmpty()) {
    value = v8::Undefined(isolate);
  }
  return value;
}

// A script's `result`, from what the browser passes on: an object comes as its
// clone. Undefined if that can't be read, as in ReadError().
v8::Local<v8::Value> ReadResult(v8::Local<v8::Context> context,
                                v8::Local<v8::Value> result) {
  if (!result->IsObject()) {
    return result;
  }
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Local<v8::Value> clone =
      ReadProperty(context, result.As<v8::Object>(), kFirefoxStorageCloneKey);
  if (!clone->IsString()) {
    return result;
  }
  // TakeFirefoxCodeResults() (firefox_execute_code.h) says undefined this way.
  if (clone.As<v8::String>()->Length() == 0) {
    return v8::Undefined(isolate);
  }
  // Also written in the page's process.
  v8::Local<v8::Value> value =
      ReadFirefoxClone(context, gin::V8ToString(isolate, clone));
  return value.IsEmpty() ? v8::Undefined(isolate).As<v8::Value>() : value;
}

void GiveOutcome(v8::Local<v8::Context> context, v8::Local<v8::Object> result) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Local<v8::Value> error = ReadProperty(context, result, "error");
  if (error->IsObject()) {
    std::ignore = result->CreateDataProperty(
        context, gin::StringToSymbol(isolate, "error"),
        ReadError(context, error.As<v8::Object>()));
  } else {
    std::ignore = result->CreateDataProperty(
        context, gin::StringToSymbol(isolate, "result"),
        ReadResult(context, ReadProperty(context, result, "result")));
  }
}

}  // namespace

void GiveFirefoxScriptingResults(v8::Local<v8::Context> context,
                                 std::string_view name,
                                 const v8::LocalVector<v8::Value>& values) {
  const bool is_execute =
      name == "scripting.executeScript" || name == "userScripts.execute";
  // tabs.executeScript() gives the frames' results themselves.
  const bool is_execute_code = name == "tabs.executeScript";
  if ((!is_execute && !is_execute_code &&
       name != "scripting.getRegisteredContentScripts") ||
      values.empty() || values[0].IsEmpty() || !values[0]->IsArray() ||
      !firefox_schema_view::IsFirefoxContext(context)) {
    return;
  }
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::HandleScope handle_scope(isolate);
  v8::Context::Scope context_scope(context);
  // V8 wants a scope for reads that could run script, as in
  // firefox_document_ids.cc.
  v8::MicrotasksScope microtasks(isolate, context->GetMicrotaskQueue(),
                                 v8::MicrotasksScope::kDoNotRunMicrotasks);
  v8::TryCatch try_catch(isolate);
  v8::Local<v8::Array> items = values[0].As<v8::Array>();
  for (uint32_t i = 0; i < items->Length(); ++i) {
    v8::Local<v8::Value> value;
    if (!items->Get(context, i).ToLocal(&value) || !value->IsObject()) {
      continue;
    }
    v8::Local<v8::Object> item = value.As<v8::Object>();
    if (is_execute_code) {
      std::ignore =
          items->CreateDataProperty(context, i, ReadResult(context, item));
    } else if (is_execute) {
      GiveOutcome(context, item);
      OrderKeys(context, item, kInjectionResultKeys);
    } else {
      OrderKeys(context, item, kContentScriptKeys);
    }
  }
}

}  // namespace extensions
