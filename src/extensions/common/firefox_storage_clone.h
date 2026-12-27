// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_COMMON_FIREFOX_STORAGE_CLONE_H_
#define EXTENSIONS_COMMON_FIREFOX_STORAGE_CLONE_H_

#include <string>

#include "base/values.h"

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): how storage.local and
// storage.session keep an add-on's values, which Firefox keeps by structured
// clone and Chromium as JSON.
//
// A value that JSON holds as it is stays that JSON, as Chromium stores it: so
// do nearly all values, those from before this format, and those that a
// browser without it must read. Any other value (a Date, a Map, undefined in
// an object, a string that isn't valid Unicode) is stored as
//
//   {"dubna-structured-clone": "<base64>"}
//
// whose bytes are what v8::ValueSerializer writes, header included, or, for a
// value with a DOM object such as an ImageData, what Blink's serializer writes,
// which starts with a version of its own. Both read their older versions, since
// IndexedDB has the same bytes on disk. A browser from before Blink's bytes
// can't read such a value: the add-on gets this dictionary.
//
// Blink's bytes name a Blob or a File by its place in a list, without its
// content, so a clone that has some is stored with that list:
//
//   {"dubna-structured-clone": "<base64>",
//    "blobs": [{"type": "image/png", "data": "<base64>"}, ...]}
//
// The renderer sends "uuid" in place of "data", the browser's own name of the
// Blob, and the browser reads the content (firefox_storage_blobs.cc).
//
// Only an item's whole value is such a dictionary, never a part of it. An
// add-on's own value that has this key at its top is stored as a clone too,
// so what is read back as a clone is always one that the bindings wrote.
//
// The add-on's renderers write and read the clones
// (extensions/renderer/bindings/firefox_storage_clone.h). The browser passes
// them on, with their Blobs' content, and takes their length
// (firefox_storage_size.h), and never reads the bytes, which come from a
// process it doesn't trust.
inline constexpr char kFirefoxStorageCloneKey[] = "dubna-structured-clone";
inline constexpr char kFirefoxStorageBlobsKey[] = "blobs";
inline constexpr char kFirefoxStorageBlobType[] = "type";
inline constexpr char kFirefoxStorageBlobData[] = "data";
inline constexpr char kFirefoxStorageBlobUuid[] = "uuid";

// The base64 of the clone that the stored `value` is, or null if it is JSON.
inline const std::string* FindFirefoxStorageClone(const base::Value& value) {
  return value.is_dict() ? value.GetDict().FindString(kFirefoxStorageCloneKey)
                         : nullptr;
}

}  // namespace extensions

#endif  // EXTENSIONS_COMMON_FIREFOX_STORAGE_CLONE_H_
