// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_BINDINGS_FIREFOX_SESSION_VALUE_JSON_H_
#define EXTENSIONS_RENDERER_BINDINGS_FIREFOX_SESSION_VALUE_JSON_H_

#include <string>
#include <string_view>

#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): Firefox keeps the value
// of sessions.setTabValue() and setWindowValue() as JSON.stringify() writes
// it: a Date becomes its ISO string and a function null. Chromium's own
// conversion of an argument of any type makes a Date an empty object and
// refuses a function.
//
// When `method` ("sessions.setTabValue") in `context`, a Firefox add-on's, is
// one of the two, this puts the value's JSON in its place in `arguments`,
// which the browser side keeps as it is. Returns the error of a value that
// JSON.stringify() refuses, such as one that holds itself; otherwise empty.
std::string StringifyFirefoxSessionValue(v8::Local<v8::Context> context,
                                         std::string_view method,
                                         v8::LocalVector<v8::Value>& arguments);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_BINDINGS_FIREFOX_SESSION_VALUE_JSON_H_
