// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_BINDINGS_FIREFOX_STORAGE_CLONE_H_
#define EXTENSIONS_RENDERER_BINDINGS_FIREFOX_STORAGE_CLONE_H_

#include <optional>
#include <string_view>
#include <vector>

#include "base/values.h"
#include "third_party/blink/public/mojom/blob/serialized_blob.mojom-forward.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): the renderer's side of
// extensions/common/firefox_storage_clone.h, which has the format.

// Whether a Firefox add-on's storage `area` ("local") keeps clones: local and
// session do. sync and managed keep JSON, in Firefox too.
bool KeepsFirefoxStorageClones(std::string_view area);

// The Blobs and Files in values, by their uuid. As long as it exists, the
// browser knows each Blob in it by that uuid.
using FirefoxStorageBlobs = std::vector<blink::mojom::SerializedBlobPtr>;

// What to store for `value`, or nullopt if it can't be cloned: a function, a
// symbol, a DOM object such as an element, or an object with one of these in
// it. Reads the value's properties, whose getters may run the add-on's script.
// Adds the Blobs and Files in the value to `blobs`: their content isn't in what
// this returns, and the browser reads it.
std::optional<base::Value> ToFirefoxStorageValue(v8::Local<v8::Context> context,
                                                 v8::Local<v8::Value> value,
                                                 FirefoxStorageBlobs& blobs);

// The value in `base64`, what V8's or Blink's serializer wrote, or an empty
// handle if it holds none.
v8::Local<v8::Value> ReadFirefoxClone(v8::Local<v8::Context> context,
                                      std::string_view base64);

// The structured clone of `value`, an object of the context `from`, as an
// object of the context `to`, or an empty handle if it can't be cloned or has
// a Blob in it.
v8::Local<v8::Value> CloneFirefoxValue(v8::Local<v8::Context> from,
                                       v8::Local<v8::Value> value,
                                       v8::Local<v8::Context> to);

// Replaces each property of `items`, an object as the bindings made it from
// what the browser sent, that is a stored clone with the value it holds. A
// clone that didn't come from the browser, a default of get(), has its Blobs in
// `blobs`.
void RestoreFirefoxStorageClones(v8::Local<v8::Context> context,
                                 v8::Local<v8::Object> items,
                                 FirefoxStorageBlobs blobs);

// Does so for each oldValue and newValue in the arguments `args` of the event
// `event_name`, if it is the onChanged of storage or of an area that keeps
// clones, in a Firefox add-on's `context`.
void RestoreFirefoxStorageChanges(v8::Local<v8::Context> context,
                                  std::string_view event_name,
                                  const v8::LocalVector<v8::Value>& args);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_BINDINGS_FIREFOX_STORAGE_CLONE_H_
