// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_BINDINGS_FIREFOX_ARGUMENT_ERRORS_H_
#define EXTENSIONS_RENDERER_BINDINGS_FIREFOX_ARGUMENT_ERRORS_H_

#include <string>
#include <string_view>

#include "v8/include/v8-forward.h"

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): the error of the argument
// `name` of a call in `context`, whose `value` the schema refused with
// Chromium's `error` ("Error at property 'js': Unexpected property: 'x'.").
// A Firefox add-on gets the text of Firefox's Schemas.sys.mjs, which add-ons
// and Firefox's tests compare: "Type error for parameter <name> (<what>)",
// where <what> is Firefox's text for the value that failed, after "Error
// processing <path>: " when that value is inside the argument ("js.0").
// Other extensions keep Chromium's "Error at parameter '<name>': ...".
std::string FirefoxArgumentError(v8::Local<v8::Context> context,
                                 std::string_view name,
                                 v8::Local<v8::Value> value,
                                 std::string_view error);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_BINDINGS_FIREFOX_ARGUMENT_ERRORS_H_
