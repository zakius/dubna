// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_BINDINGS_FIREFOX_SCRIPT_ARGUMENTS_H_
#define EXTENSIONS_RENDERER_BINDINGS_FIREFOX_SCRIPT_ARGUMENTS_H_

#include <string>
#include <string_view>

#include "base/values.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): Firefox hands the function
// of scripting.executeScript() its `args` as JSON.stringify() writes them, so
// undefined becomes null. Chromium's own conversion refuses undefined.
//
// When `method` ("scripting.executeScript") in `context`, a Firefox add-on's,
// is that one, this puts what comes back from JSON in place of the `args` in
// `arguments`. Returns Firefox's error for `args` that JSON.stringify()
// refuses, such as the window; otherwise empty.
std::string CopyFirefoxScriptArguments(v8::Local<v8::Context> context,
                                       std::string_view method,
                                       v8::LocalVector<v8::Value>& arguments);

// contentScripts and userScripts take manifest.MatchPattern. Check the
// parsed values before a promise is created, without rereading JS getters.
std::string FirefoxScriptPatternError(v8::Local<v8::Context> context,
                                      std::string_view method,
                                      const base::ListValue& arguments);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_BINDINGS_FIREFOX_SCRIPT_ARGUMENTS_H_
