// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_BINDINGS_FIREFOX_ANSWER_H_
#define EXTENSIONS_RENDERER_BINDINGS_FIREFOX_ANSWER_H_

#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): what a runtime.onMessage
// listener answers with. Firefox clones it from outside the add-on, where it
// doesn't see an object's functions, accessors and Proxy objects, so an answer
// arrives without them. A message that is sent can't have them, in Firefox
// either.
//
// `value` is an answer in `context` that can't be cloned. Returns it without
// what Firefox doesn't see, or an empty handle if it isn't a Firefox add-on's.
// Something else in it may still be in the way, such as a symbol.
v8::Local<v8::Value> ClearFirefoxAnswer(v8::Local<v8::Context> context,
                                        v8::Local<v8::Value> value);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_BINDINGS_FIREFOX_ANSWER_H_
