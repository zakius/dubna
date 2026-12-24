// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_BINDINGS_FIREFOX_SAFE_INTEGER_H_
#define EXTENSIONS_RENDERER_BINDINGS_FIREFOX_SAFE_INTEGER_H_

#include "v8/include/v8-forward.h"

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): Firefox's schemas take
// any safe integer where an integer goes (Schemas.sys.mjs), Chromium's only one
// of 32 bits. Add-ons ask for all results of a search with
// `maxResults: Number.MAX_SAFE_INTEGER`, which Chromium refuses.
//
// Returns `value`, or the nearest 32-bit integer when `value` is a safe integer
// over 32 bits and `context` a Firefox add-on's.
v8::Local<v8::Value> FirefoxSafeInteger(v8::Local<v8::Context> context,
                                        v8::Local<v8::Value> value);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_BINDINGS_FIREFOX_SAFE_INTEGER_H_
