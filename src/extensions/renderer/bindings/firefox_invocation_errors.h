// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_BINDINGS_FIREFOX_INVOCATION_ERRORS_H_
#define EXTENSIONS_RENDERER_BINDINGS_FIREFOX_INVOCATION_ERRORS_H_

#include <string>
#include <string_view>

#include "v8/include/v8-forward.h"

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): the TypeError's text for
// a call of `method_name` ("bookmarks.search") whose arguments in `context`
// fail with Chromium's `error`. Where they fit no signature, Firefox says
// "Incorrect argument types for bookmarks.search.", which add-ons and
// Firefox's tests compare; a Firefox add-on gets that. Other errors, and other
// extensions, keep Chromium's "Error in invocation of ..." with
// `expected_signature`.
std::string FirefoxInvocationError(v8::Local<v8::Context> context,
                                   std::string_view method_name,
                                   std::string_view expected_signature,
                                   std::string_view error);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_BINDINGS_FIREFOX_INVOCATION_ERRORS_H_
