// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_FIREFOX_STORAGE_H_
#define EXTENSIONS_RENDERER_FIREFOX_STORAGE_H_

#include <string_view>

#include "extensions/renderer/bindings/api_binding_types.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace base {
class Value;
}

namespace gin {
class Arguments;
}

namespace extensions {

class APIRequestHandler;
class APISignature;
class APITypeReferenceMap;

// Firefox add-ons (dubna's webextensions/README.md): storage.local and
// storage.session keep values by structured clone, as in Firefox, where
// Chromium's bindings turn them to JSON (firefox_storage_clone.h).
//
// storage.sync keeps JSON in Firefox too, but as JSON.stringify() makes it.
//
// Answers `call`, a Firefox add-on's get() or set() (`method`) on such an
// `area` in `context`, and returns true. set() stores its items as clones, or
// as JSON in sync, and rejects with Firefox's DataCloneError when one can't be
// stored; get() gives what the clones hold, and its defaults are clones too.
// Any other call goes on as Chromium's, get() on sync too: this returns false.
bool HandleFirefoxStorageCall(v8::Local<v8::Context> context,
                              std::string_view area,
                              std::string_view method,
                              const APISignature& signature,
                              const APITypeReferenceMap& type_refs,
                              APIRequestHandler& request_handler,
                              gin::Arguments& call);

// Firefox add-ons: storage.sync.get() and storage.managed.get() with an object
// read each of the object's keys, as in Firefox, also one whose default is
// undefined. Chromium's bindings drop such a key on its way to the browser, so
// get({key: undefined}) read nothing. For a Firefox add-on's object with such
// a key, this replaces `keys`, the object as the bindings parsed it, with the
// list of all its keys, and returns the result modifier that puts in the
// result the defaults of the keys the area doesn't have, undefined for those
// without one. For any other call it leaves `keys` as it is and returns a null
// modifier. `arguments` are get()'s arguments as the add-on passed them.
binding::ResultModifierFunction FirefoxStorageGetDefaults(
    v8::Local<v8::Context> context,
    const v8::LocalVector<v8::Value>& arguments,
    base::Value& keys);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_FIREFOX_STORAGE_H_
