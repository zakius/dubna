// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/firefox_storage.h"

#include <stdint.h>

#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/strings/strcat.h"
#include "base/values.h"
#include "content/public/renderer/v8_value_converter.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/renderer/bindings/api_binding_util.h"
#include "extensions/renderer/bindings/api_invocation_errors.h"
#include "extensions/renderer/bindings/api_request_handler.h"
#include "extensions/renderer/bindings/api_signature.h"
#include "extensions/renderer/bindings/firefox_storage_clone.h"
#include "extensions/renderer/get_script_context.h"
#include "extensions/renderer/script_context.h"
#include "gin/arguments.h"
#include "gin/converter.h"
#include "third_party/blink/public/mojom/blob/serialized_blob.mojom.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-json.h"
#include "v8/include/v8-microtask-queue.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"

namespace extensions {

namespace {

bool InFirefoxAddOn(const ScriptContext& script_context) {
  const Extension* extension = script_context.extension();
  return extension && IsFirefoxAddOn(*extension);
}

// Puts `value` in `items` as `key`, unless the area gave `key`.
void AddDefault(v8::Local<v8::Context> context,
                v8::Local<v8::Object> items,
                const std::string& key,
                v8::Local<v8::Value> value) {
  v8::Local<v8::String> name = gin::StringToV8(v8::Isolate::GetCurrent(), key);
  bool has_key = false;
  if (!items->HasOwnProperty(context, name).To(&has_key) || has_key) {
    return;
  }
  std::ignore = items->CreateDataProperty(context, name, value);
}

binding::V8ArgumentList AddDefaults(base::DictValue defaults,
                                    std::vector<std::string> undefined_keys,
                                    const binding::V8ArgumentList& result,
                                    v8::Local<v8::Context> context,
                                    binding::AsyncResponseType) {
  if (result.empty() || !result[0]->IsObject()) {
    return result;
  }
  v8::Local<v8::Object> items = result[0].As<v8::Object>();
  std::unique_ptr<content::V8ValueConverter> converter =
      content::V8ValueConverter::Create();
  for (const auto [key, value] : defaults) {
    AddDefault(context, items, key, converter->ToV8Value(value, context));
  }
  for (const std::string& key : undefined_keys) {
    AddDefault(context, items, key, v8::Undefined(v8::Isolate::GetCurrent()));
  }
  return result;
}

// What storage.sync stores for `value`, as Firefox's
// ExtensionStorage.sanitize() has it: what JSON.parse() makes of
// JSON.stringify(). So toJSON() is called, and a Date is its ISO string, where
// Chromium's bindings make {} of it. nullopt for a function or an object in
// itself, which have no JSON.
std::optional<base::Value> ToFirefoxSyncValue(v8::Local<v8::Context> context,
                                              v8::Local<v8::Value> value) {
  if (value->IsUndefined()) {
    return base::Value();
  }
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::MicrotasksScope microtasks(isolate, context->GetMicrotaskQueue(),
                                 v8::MicrotasksScope::kDoNotRunMicrotasks);
  v8::Local<v8::String> json;
  if (!v8::JSON::Stringify(context, value).ToLocal(&json)) {
    return std::nullopt;
  }
  // A function's is the text "undefined", which isn't JSON.
  return base::JSONReader::Read(
      gin::V8ToString(isolate, json),
      base::JSON_PARSE_RFC | base::JSON_REPLACE_INVALID_CHARACTERS);
}

// `items`, an object of the add-on's, as the values that `area` stores, or
// nullopt if it can't store one. Adds the Blobs in them to `blobs`.
std::optional<base::DictValue> ToStoredItems(v8::Local<v8::Context> context,
                                             v8::Local<v8::Object> items,
                                             std::string_view area,
                                             FirefoxStorageBlobs& blobs) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  // What a getter throws refuses the call too.
  v8::TryCatch try_catch(isolate);
  v8::Local<v8::Array> names;
  if (!items->GetOwnPropertyNames(context).ToLocal(&names)) {
    return std::nullopt;
  }
  base::DictValue stored;
  for (uint32_t i = 0; i < names->Length(); ++i) {
    v8::Local<v8::Value> name;
    v8::Local<v8::Value> item;
    if (!names->Get(context, i).ToLocal(&name) ||
        !items->Get(context, name).ToLocal(&item)) {
      return std::nullopt;
    }
    std::optional<base::Value> value =
        KeepsFirefoxStorageClones(area)
            ? ToFirefoxStorageValue(context, item, blobs)
            : ToFirefoxSyncValue(context, item);
    if (!value) {
      return std::nullopt;
    }
    v8::String::Utf8Value key(isolate, name);
    stored.Set(std::string_view(*key, key.length()), *std::move(value));
  }
  return stored;
}

// get()'s result modifier. `defaults` are stored values, as `result`'s are, but
// have their Blobs in `blobs`.
binding::V8ArgumentList RestoreItems(base::DictValue defaults,
                                     FirefoxStorageBlobs blobs,
                                     const binding::V8ArgumentList& result,
                                     v8::Local<v8::Context> context,
                                     binding::AsyncResponseType type) {
  if (result.empty() || !result[0]->IsObject()) {
    return result;
  }
  binding::V8ArgumentList items =
      AddDefaults(std::move(defaults), {}, result, context, type);
  RestoreFirefoxStorageClones(context, items[0].As<v8::Object>(),
                              std::move(blobs));
  return items;
}

// set()'s result modifier when its items have `blobs`, which the browser must
// still find when it starts to read them.
binding::V8ArgumentList KeepBlobs(FirefoxStorageBlobs blobs,
                                  const binding::V8ArgumentList& result,
                                  v8::Local<v8::Context> context,
                                  binding::AsyncResponseType type) {
  return result;
}

}  // namespace

bool HandleFirefoxStorageCall(v8::Local<v8::Context> context,
                              std::string_view area,
                              std::string_view method,
                              const APISignature& signature,
                              const APITypeReferenceMap& type_refs,
                              APIRequestHandler& request_handler,
                              gin::Arguments& call) {
  const bool keeps_clones = KeepsFirefoxStorageClones(area);
  if (!(method == "set" && (keeps_clones || area == "sync")) &&
      !(method == "get" && keeps_clones)) {
    return false;
  }
  ScriptContext* script_context = GetScriptContextFromV8Context(context);
  if (!script_context || !InFirefoxAddOn(*script_context)) {
    return false;
  }

  // The items of set(), or the defaults of get(). The bindings would turn them
  // to JSON, so they check the call with an empty object in their place.
  v8::LocalVector<v8::Value> arguments = call.GetAll();
  const bool has_items = !arguments.empty() && arguments[0]->IsObject() &&
                         !arguments[0]->IsArray() &&
                         !arguments[0]->IsFunction();
  std::optional<base::DictValue> items;
  FirefoxStorageBlobs blobs;
  if (has_items) {
    items = ToStoredItems(context, arguments[0].As<v8::Object>(), area, blobs);
    // A getter may have removed the call's frame.
    if (!binding::IsContextValid(context)) {
      return true;
    }
    arguments[0] = v8::Object::New(v8::Isolate::GetCurrent());
  }

  const std::string full_name = base::StrCat({"storage.", method});
  APISignature::JSONParseResult parse_result =
      signature.ParseArgumentsToJSON(context, arguments, type_refs);
  if (!parse_result.succeeded()) {
    call.ThrowTypeError(api_errors::InvocationError(
        full_name, signature.GetExpectedSignature(), *parse_result.error));
    return true;
  }

  if (has_items && !items) {
    APIRequestHandler::RequestDetails request =
        request_handler.AddPendingRequest(context, parse_result.async_type,
                                          parse_result.callback,
                                          binding::ResultModifierFunction());
    request_handler.CompleteRequest(
        request.request_id, base::ListValue(),
        "DataCloneError: The object could not be cloned.");
    if (!request.promise.IsEmpty()) {
      call.Return(request.promise);
    }
    return true;
  }

  base::ListValue& request_arguments = *parse_result.arguments_list;
  binding::ResultModifierFunction result_modifier;
  if (method == "get") {
    base::DictValue defaults;
    if (items) {
      base::ListValue keys;
      for (const auto [key, value] : *items) {
        keys.Append(key);
      }
      request_arguments[0] = base::Value(std::move(keys));
      defaults = *std::move(items);
    }
    result_modifier =
        base::BindOnce(&RestoreItems, std::move(defaults), std::move(blobs));
  } else if (items) {
    request_arguments[0] = base::Value(*std::move(items));
    if (!blobs.empty()) {
      result_modifier = base::BindOnce(&KeepBlobs, std::move(blobs));
    }
  }
  request_arguments.Insert(request_arguments.begin(), base::Value(area));

  v8::Local<v8::Promise> promise = request_handler.StartRequest(
      context, full_name, std::move(request_arguments), parse_result.async_type,
      parse_result.callback, v8::Local<v8::Function>(),
      std::move(result_modifier));
  if (!promise.IsEmpty()) {
    call.Return(promise);
  }
  return true;
}

binding::ResultModifierFunction FirefoxStorageGetDefaults(
    v8::Local<v8::Context> context,
    const v8::LocalVector<v8::Value>& arguments,
    base::Value& keys) {
  // Only the object form parses to a dictionary, and it is get()'s first
  // argument.
  if (!keys.is_dict() || arguments.empty() || !arguments[0]->IsObject()) {
    return binding::ResultModifierFunction();
  }
  ScriptContext* script_context = GetScriptContextFromV8Context(context);
  if (!script_context || !InFirefoxAddOn(*script_context)) {
    return binding::ResultModifierFunction();
  }

  // The keys the bindings dropped are the object's own enumerable keys, the
  // list the bindings read, that the parsed object lacks. Should listing them
  // throw this time (a proxy), the call goes on as Chromium's.
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::TryCatch try_catch(isolate);
  v8::Local<v8::Array> names;
  if (!arguments[0].As<v8::Object>()->GetOwnPropertyNames(context).ToLocal(
          &names)) {
    return binding::ResultModifierFunction();
  }
  base::DictValue& defaults = keys.GetDict();
  std::vector<std::string> undefined_keys;
  for (uint32_t i = 0; i < names->Length(); ++i) {
    v8::Local<v8::Value> name;
    if (!names->Get(context, i).ToLocal(&name)) {
      return binding::ResultModifierFunction();
    }
    v8::String::Utf8Value utf8_name(isolate, name);
    std::string key(*utf8_name, utf8_name.length());
    if (!defaults.contains(key)) {
      undefined_keys.push_back(std::move(key));
    }
  }
  if (undefined_keys.empty()) {
    return binding::ResultModifierFunction();
  }

  base::ListValue all_keys;
  for (const auto [key, value] : defaults) {
    all_keys.Append(key);
  }
  for (const std::string& key : undefined_keys) {
    all_keys.Append(key);
  }
  base::DictValue taken_defaults = std::move(defaults);
  keys = base::Value(std::move(all_keys));
  return base::BindOnce(&AddDefaults, std::move(taken_defaults),
                        std::move(undefined_keys));
}

}  // namespace extensions
