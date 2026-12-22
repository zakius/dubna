// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_FIREFOX_STORAGE_H_
#define EXTENSIONS_RENDERER_FIREFOX_STORAGE_H_

#include "extensions/renderer/bindings/api_binding_types.h"
#include "v8/include/v8-forward.h"

namespace base {
class Value;
}

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): storage.*.get() with an
// object reads each of the object's keys, as in Firefox, also one whose default
// is undefined. Chromium's bindings drop such a key on its way to the browser,
// so get({key: undefined}) read nothing. For a Firefox add-on's object with
// such a key, this replaces `keys`, the object as the bindings parsed it, with
// the list of all its keys, and returns the result modifier that puts in the
// result the defaults of the keys the area doesn't have, undefined for those
// without one. For any other call it leaves `keys` as it is and returns a null
// modifier. `arguments` are get()'s arguments as the add-on passed them.
binding::ResultModifierFunction FirefoxStorageGetDefaults(
    v8::Local<v8::Context> context,
    const v8::LocalVector<v8::Value>& arguments,
    base::Value& keys);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_FIREFOX_STORAGE_H_
