// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/bindings/firefox_storage_clone.h"

#include <stdint.h>
#include <stdlib.h>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "base/base64.h"
#include "base/check.h"
#include "base/compiler_specific.h"
#include "base/containers/heap_array.h"
#include "base/containers/span.h"
#include "base/containers/to_vector.h"
#include "base/memory/free_deleter.h"
#include "base/strings/string_util.h"
#include "base/unguessable_token.h"
#include "base/values.h"
#include "extensions/common/firefox_storage_clone.h"
#include "extensions/renderer/bindings/firefox_schema_view.h"
#include "gin/converter.h"
#include "gin/dictionary.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "third_party/blink/public/common/messaging/cloneable_message.h"
#include "third_party/blink/public/mojom/blob/blob.mojom.h"
#include "third_party/blink/public/mojom/blob/serialized_blob.mojom.h"
#include "third_party/blink/public/web/web_serialized_script_value.h"
#include "v8/include/v8-array-buffer.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-microtask-queue.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-value-serializer.h"

namespace extensions {

namespace {

// How deep a value may nest and stay JSON, the bindings' own limit
// (v8_value_converter_impl.cc). JSON files and IPC take about twice that.
constexpr int kMaxJsonLevels = 100;

// From malloc(), as V8 gives them, so that a large value isn't copied once
// more.
using CloneBytes = base::HeapArray<uint8_t, base::FreeDeleter>;

// SAFETY: every caller's `data` is a buffer from malloc() that holds `size`
// bytes.
CloneBytes TakeBytes(uint8_t* data, size_t size) {
  return UNSAFE_BUFFERS(CloneBytes::FromOwningPointer(data, size));
}

struct Clone {
  CloneBytes bytes;
  // The Blobs and Files that `bytes` name, each by its index here.
  FirefoxStorageBlobs blobs;
};

// Without a delegate, V8 takes a DOM object for a plain one and writes {}.
// The default WriteHostObject() refuses it, and Blink's serializer gets the
// value then.
class CloneDelegate : public v8::ValueSerializer::Delegate {
 public:
  void ThrowDataCloneError(v8::Local<v8::String> message) override {
    v8::Isolate::GetCurrent()->ThrowException(v8::Exception::Error(message));
  }
  bool HasCustomHostObject(v8::Isolate*) override { return true; }
  v8::Maybe<bool> IsHostObject(v8::Isolate*,
                               v8::Local<v8::Object> object) override {
    return v8::Just(object->IsApiWrapper());
  }
};

// `value` as Blink writes it, with DOM objects such as an ImageData, or nullopt
// if it can't be cloned.
std::optional<Clone> SerializeWithDomObjects(v8::Isolate* isolate,
                                             v8::Local<v8::Value> value) {
  blink::WebSerializedScriptValue serialized =
      blink::WebSerializedScriptValue::Serialize(isolate, value);
  if (!serialized.IsValid()) {
    return std::nullopt;
  }
  blink::CloneableMessage message =
      serialized.GetCloneableMessage(base::UnguessableToken::Create());
  if (!message.file_system_access_tokens.empty()) {
    return std::nullopt;
  }
  const size_t size = message.encoded_message.size();
  auto* data = static_cast<uint8_t*>(malloc(size));
  CHECK(data);
  CloneBytes bytes = TakeBytes(data, size);
  bytes.copy_from(message.encoded_message);
  return Clone{std::move(bytes), std::move(message.blobs)};
}

std::optional<Clone> Serialize(v8::Local<v8::Context> context,
                               v8::Local<v8::Value> value) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::TryCatch try_catch(isolate);
  CloneDelegate delegate;
  v8::ValueSerializer serializer(isolate, &delegate);
  serializer.WriteHeader();
  if (!serializer.WriteValue(context, value).FromMaybe(false)) {
    try_catch.Reset();
    return SerializeWithDomObjects(isolate, value);
  }
  auto [data, size] = serializer.Release();
  return Clone{TakeBytes(data, size), {}};
}

// The value in `bytes` that SerializeWithDomObjects() gave, with its `blobs`,
// or an empty handle.
v8::Local<v8::Value> DeserializeWithDomObjects(v8::Isolate* isolate,
                                               base::span<const uint8_t> bytes,
                                               FirefoxStorageBlobs blobs) {
  blink::CloneableMessage message;
  message.owned_encoded_message = base::ToVector(bytes);
  message.encoded_message = message.owned_encoded_message;
  message.blobs = std::move(blobs);
  message.sender_agent_cluster_id = base::UnguessableToken::Create();
  blink::WebSerializedScriptValue serialized =
      blink::WebSerializedScriptValue::CreateFromCloneableMessage(
          std::move(message));
  if (!serialized.IsValid()) {
    return v8::Local<v8::Value>();
  }
  return serialized.Deserialize(isolate).value_or(v8::Local<v8::Value>());
}

// The value in `bytes`, which name `blobs`, or an empty handle if they hold
// none.
v8::Local<v8::Value> Deserialize(v8::Local<v8::Context> context,
                                 base::span<const uint8_t> bytes,
                                 FirefoxStorageBlobs blobs) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::TryCatch try_catch(isolate);
  v8::ValueDeserializer deserializer(isolate, bytes.data(), bytes.size());
  v8::Local<v8::Value> value;
  if (!deserializer.ReadHeader(context).FromMaybe(false) ||
      !deserializer.ReadValue(context).ToLocal(&value)) {
    // Blink's bytes start with a version of its own, which V8 doesn't read.
    try_catch.Reset();
    return DeserializeWithDomObjects(isolate, bytes, std::move(blobs));
  }
  return value;
}

// A new Blob with `data`, or null if the add-on's script broke the page's Blob.
blink::mojom::SerializedBlobPtr MakeBlob(v8::Local<v8::Context> context,
                                         const std::string& type,
                                         base::span<const uint8_t> data) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Local<v8::Value> constructor;
  if (!context->Global()
           ->Get(context, gin::StringToSymbol(isolate, "Blob"))
           .ToLocal(&constructor) ||
      !constructor->IsFunction()) {
    return nullptr;
  }
  v8::Local<v8::ArrayBuffer> buffer =
      v8::ArrayBuffer::New(isolate, data.size());
  // SAFETY: V8 gives the start and the length of the buffer it made.
  UNSAFE_BUFFERS(
      base::span(static_cast<uint8_t*>(buffer->Data()), buffer->ByteLength()))
      .copy_from(data);
  v8::Local<v8::Value> part = buffer;
  gin::Dictionary options = gin::Dictionary::CreateEmpty(isolate);
  options.Set("type", type);
  v8::Local<v8::Value> args[] = {v8::Array::New(isolate, &part, 1),
                                 gin::ConvertToV8(isolate, options)};
  v8::Local<v8::Object> object;
  if (!constructor.As<v8::Function>()
           ->NewInstance(context, std::size(args), args)
           .ToLocal(&object)) {
    return nullptr;
  }
  std::optional<Clone> clone = SerializeWithDomObjects(isolate, object);
  return clone && clone->blobs.size() == 1 ? std::move(clone->blobs[0])
                                           : nullptr;
}

// The Blobs of `stored`, a stored clone: new ones with the content that the
// browser gives, or those of `live` that it names. nullopt if one has neither.
std::optional<FirefoxStorageBlobs> RestoreBlobs(v8::Local<v8::Context> context,
                                                v8::Local<v8::Object> stored,
                                                FirefoxStorageBlobs& live) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  FirefoxStorageBlobs blobs;
  v8::LocalVector<v8::Object> entries(isolate);
  if (!gin::Dictionary(isolate, stored)
           .Get(kFirefoxStorageBlobsKey, &entries)) {
    return blobs;
  }
  for (v8::Local<v8::Object> object : entries) {
    gin::Dictionary entry(isolate, object);
    std::string type;
    std::string base64;
    std::string uuid;
    blink::mojom::SerializedBlobPtr blob;
    if (entry.Get(kFirefoxStorageBlobType, &type) &&
        entry.Get(kFirefoxStorageBlobData, &base64)) {
      if (std::optional<std::vector<uint8_t>> data =
              base::Base64Decode(base64)) {
        blob = MakeBlob(context, type, *data);
      }
    } else if (entry.Get(kFirefoxStorageBlobUuid, &uuid)) {
      auto found = std::ranges::find_if(live, [&uuid](const auto& candidate) {
        return candidate && candidate->uuid == uuid;
      });
      if (found != live.end()) {
        blob = std::move(*found);
      }
    }
    if (!blob) {
      return std::nullopt;
    }
    blobs.push_back(std::move(blob));
  }
  return blobs;
}

// `text` in UTF-8, or nullopt if it has half of a surrogate pair, which UTF-8
// can't hold.
std::optional<std::string> ToUtf8(v8::Local<v8::String> text) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  std::string utf8(text->Utf8Length(isolate), '\0');
  text->WriteUtf8(isolate, utf8.data(), utf8.size());
  if (!base::IsStringUTF8AllowingNoncharacters(utf8)) {
    return std::nullopt;
  }
  return utf8;
}

// `value` as JSON, or nullopt if JSON can't hold it as it is. `value` is a
// primitive or what Deserialize() gave: its objects are plain or a built-in
// type's, which their prototype tells apart, and have no getters. An object
// that is in the value twice becomes two; one in itself runs out of `levels`.
std::optional<base::Value> ToJson(v8::Local<v8::Context> context,
                                  v8::Local<v8::Value> value,
                                  int levels) {
  if (levels == 0) {
    return std::nullopt;
  }
  if (value->IsNull()) {
    return base::Value();
  }
  if (value->IsBoolean()) {
    return base::Value(value->IsTrue());
  }
  if (value->IsInt32()) {
    return base::Value(value.As<v8::Int32>()->Value());
  }
  if (value->IsNumber()) {
    double number = value.As<v8::Number>()->Value();
    // This zero is -0, as 0 is an Int32. JSON files keep it as 0.
    if (!std::isfinite(number) || number == 0) {
      return std::nullopt;
    }
    return base::Value(number);
  }
  if (value->IsString()) {
    std::optional<std::string> text = ToUtf8(value.As<v8::String>());
    return text ? std::optional(base::Value(*std::move(text))) : std::nullopt;
  }
  if (!value->IsObject()) {
    return std::nullopt;
  }

  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::HandleScope handle_scope(isolate);
  v8::Local<v8::Object> object = value.As<v8::Object>();
  const bool is_array = value->IsArray();
  if (!is_array &&
      object->GetPrototype() != v8::Object::New(isolate)->GetPrototype()) {
    return std::nullopt;
  }
  // An array's items are read by index below, so that a hole counts too.
  v8::Local<v8::Array> names;
  if (!object
           ->GetPropertyNames(context, v8::KeyCollectionMode::kOwnOnly,
                              static_cast<v8::PropertyFilter>(
                                  v8::ONLY_ENUMERABLE | v8::SKIP_SYMBOLS),
                              is_array ? v8::IndexFilter::kSkipIndices
                                       : v8::IndexFilter::kIncludeIndices,
                              v8::KeyConversionMode::kConvertToString)
           .ToLocal(&names)) {
    return std::nullopt;
  }

  if (is_array) {
    if (names->Length() > 0) {
      return std::nullopt;
    }
    base::ListValue list;
    for (uint32_t i = 0; i < value.As<v8::Array>()->Length(); ++i) {
      v8::HandleScope item_scope(isolate);
      v8::Local<v8::Value> item;
      if (!object->Get(context, i).ToLocal(&item)) {
        return std::nullopt;
      }
      std::optional<base::Value> json = ToJson(context, item, levels - 1);
      if (!json) {
        return std::nullopt;
      }
      list.Append(*std::move(json));
    }
    return base::Value(std::move(list));
  }

  base::DictValue dict;
  for (uint32_t i = 0; i < names->Length(); ++i) {
    v8::HandleScope item_scope(isolate);
    v8::Local<v8::Value> name;
    v8::Local<v8::Value> item;
    if (!names->Get(context, i).ToLocal(&name) ||
        !object->Get(context, name).ToLocal(&item)) {
      return std::nullopt;
    }
    std::optional<std::string> key = ToUtf8(name.As<v8::String>());
    std::optional<base::Value> json = ToJson(context, item, levels - 1);
    if (!key || !json) {
      return std::nullopt;
    }
    dict.Set(*key, *std::move(json));
  }
  return base::Value(std::move(dict));
}

}  // namespace

bool KeepsFirefoxStorageClones(std::string_view area) {
  return area == "local" || area == "session";
}

std::optional<base::Value> ToFirefoxStorageValue(v8::Local<v8::Context> context,
                                                 v8::Local<v8::Value> value,
                                                 FirefoxStorageBlobs& blobs) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::HandleScope handle_scope(isolate);
  v8::Context::Scope context_scope(context);
  v8::MicrotasksScope microtasks(isolate, context->GetMicrotaskQueue(),
                                 v8::MicrotasksScope::kDoNotRunMicrotasks);
  // A primitive is its own clone: a long string isn't copied for nothing.
  if (!value->IsObject()) {
    if (std::optional<base::Value> json =
            ToJson(context, value, kMaxJsonLevels)) {
      return json;
    }
  }
  std::optional<Clone> serialized = Serialize(context, value);
  if (!serialized) {
    return std::nullopt;
  }
  base::DictValue stored;
  if (!serialized->blobs.empty()) {
    base::ListValue entries;
    for (blink::mojom::SerializedBlobPtr& blob : serialized->blobs) {
      // The answer also says that the browser has got the Blob.
      mojo::Remote<blink::mojom::Blob> remote(std::move(blob->blob));
      remote->GetInternalUUID(&blob->uuid);
      blob->blob = remote.Unbind();
      entries.Append(base::DictValue()
                         .Set(kFirefoxStorageBlobType, blob->content_type)
                         .Set(kFirefoxStorageBlobUuid, blob->uuid));
      blobs.push_back(std::move(blob));
    }
    stored.Set(kFirefoxStorageCloneKey, base::Base64Encode(serialized->bytes));
    stored.Set(kFirefoxStorageBlobsKey, std::move(entries));
    return base::Value(std::move(stored));
  }
  // Whether JSON can hold the value is asked of its clone: the serializer has
  // read the getters and taken a class's instances for plain objects. What
  // can't be read back, as V8 leaves a WebAssembly.Module, isn't cloned.
  v8::Local<v8::Value> clone = Deserialize(context, serialized->bytes, {});
  if (clone.IsEmpty()) {
    return std::nullopt;
  }
  if (std::optional<base::Value> json = ToJson(context, clone, kMaxJsonLevels);
      json && !FindFirefoxStorageClone(*json)) {
    return json;
  }
  stored.Set(kFirefoxStorageCloneKey, base::Base64Encode(serialized->bytes));
  return base::Value(std::move(stored));
}

v8::Local<v8::Value> ReadFirefoxClone(v8::Local<v8::Context> context,
                                      std::string_view base64) {
  std::optional<std::vector<uint8_t>> bytes = base::Base64Decode(base64);
  return bytes ? Deserialize(context, *bytes, {}) : v8::Local<v8::Value>();
}

v8::Local<v8::Value> CloneFirefoxValue(v8::Local<v8::Context> from,
                                       v8::Local<v8::Value> value,
                                       v8::Local<v8::Context> to) {
  std::optional<Clone> clone;
  {
    v8::Context::Scope from_scope(from);
    clone = Serialize(from, value);
  }
  if (!clone || !clone->blobs.empty()) {
    return v8::Local<v8::Value>();
  }
  v8::Context::Scope to_scope(to);
  return Deserialize(to, clone->bytes, {});
}

void RestoreFirefoxStorageClones(v8::Local<v8::Context> context,
                                 v8::Local<v8::Object> items,
                                 FirefoxStorageBlobs blobs) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::HandleScope handle_scope(isolate);
  v8::Context::Scope context_scope(context);
  v8::MicrotasksScope microtasks(isolate, context->GetMicrotaskQueue(),
                                 v8::MicrotasksScope::kDoNotRunMicrotasks);
  v8::TryCatch try_catch(isolate);
  v8::Local<v8::String> clone_key =
      gin::StringToSymbol(isolate, kFirefoxStorageCloneKey);
  v8::Local<v8::Array> names;
  if (!items->GetOwnPropertyNames(context).ToLocal(&names)) {
    return;
  }
  for (uint32_t i = 0; i < names->Length(); ++i) {
    v8::HandleScope item_scope(isolate);
    v8::Local<v8::Value> name;
    v8::Local<v8::Value> item;
    v8::Local<v8::Value> base64;
    if (!names->Get(context, i).ToLocal(&name) ||
        !items->Get(context, name).ToLocal(&item) || !item->IsObject() ||
        !item.As<v8::Object>()
             ->HasOwnProperty(context, clone_key)
             .FromMaybe(false) ||
        !item.As<v8::Object>()->Get(context, clone_key).ToLocal(&base64) ||
        !base64->IsString()) {
      continue;
    }
    std::optional<std::vector<uint8_t>> bytes =
        base::Base64Decode(gin::V8ToString(isolate, base64));
    std::optional<FirefoxStorageBlobs> item_blobs =
        RestoreBlobs(context, item.As<v8::Object>(), blobs);
    // Only damaged data, or that of a later V8, has no value. It stays as it
    // is.
    if (!bytes || !item_blobs) {
      continue;
    }
    v8::Local<v8::Value> value =
        Deserialize(context, *bytes, *std::move(item_blobs));
    if (!value.IsEmpty()) {
      std::ignore = items->Set(context, name, value);
    }
  }
}

void RestoreFirefoxStorageChanges(v8::Local<v8::Context> context,
                                  std::string_view event_name,
                                  const v8::LocalVector<v8::Value>& args) {
  if (!event_name.starts_with("storage.") || args.empty() ||
      !args[0]->IsObject() || !firefox_schema_view::IsFirefoxContext(context)) {
    return;
  }
  // storage.onChanged names the area in its second argument, and an area's
  // own event in its name.
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  std::string area;
  if (event_name == "storage.onChanged") {
    if (args.size() > 1) {
      gin::ConvertFromV8(isolate, args[1], &area);
    }
  } else if (event_name == "storage.local.onChanged") {
    area = "local";
  } else if (event_name == "storage.session.onChanged") {
    area = "session";
  }
  if (!KeepsFirefoxStorageClones(area)) {
    return;
  }

  v8::HandleScope handle_scope(isolate);
  v8::MicrotasksScope microtasks(isolate, context->GetMicrotaskQueue(),
                                 v8::MicrotasksScope::kDoNotRunMicrotasks);
  v8::Local<v8::Object> changes = args[0].As<v8::Object>();
  v8::Local<v8::Array> names;
  if (!changes->GetOwnPropertyNames(context).ToLocal(&names)) {
    return;
  }
  for (uint32_t i = 0; i < names->Length(); ++i) {
    v8::HandleScope change_scope(isolate);
    v8::Local<v8::Value> name;
    v8::Local<v8::Value> change;
    if (names->Get(context, i).ToLocal(&name) &&
        changes->Get(context, name).ToLocal(&change) && change->IsObject()) {
      RestoreFirefoxStorageClones(context, change.As<v8::Object>(), {});
    }
  }
}

}  // namespace extensions
