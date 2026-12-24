// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_API_STORAGE_FIREFOX_STORAGE_SIZE_H_
#define EXTENSIONS_BROWSER_API_STORAGE_FIREFOX_STORAGE_SIZE_H_

#include <stddef.h>

#include <string_view>

#include "extensions/browser/api/storage/storage_frontend.h"

namespace base {
class Value;
}

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): the bytes that Firefox
// counts for an item of storage.local or storage.session, in getBytesInUse()
// and against storage.session's quota: the key's length in JavaScript
// characters and the size of the value's structured clone, the format Firefox
// keeps it in. Chromium counts local's JSON, and of session's items only the
// memory a value takes outside its own object, so a short string, a number or
// a key counted 0 bytes. The value here is the one this browser keeps. JSON's
// types get the size of Firefox's clone. A stored clone
// (firefox_storage_clone.h) is V8's, more compact than Firefox's, and counts
// its own bytes: the browser doesn't read them. The content of its Blobs counts
// too, which Firefox leaves out: here it is in the same storage, and in the
// browser's memory for storage.session.
size_t FirefoxStorageItemSize(std::string_view key, const base::Value& value);

// The sizes of the items in `result` together.
size_t FirefoxStorageSize(StorageFrontend::GetResult result);

}  // namespace extensions

#endif  // EXTENSIONS_BROWSER_API_STORAGE_FIREFOX_STORAGE_SIZE_H_
