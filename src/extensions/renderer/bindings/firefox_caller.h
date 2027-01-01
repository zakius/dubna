// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_BINDINGS_FIREFOX_CALLER_H_
#define EXTENSIONS_RENDERER_BINDINGS_FIREFOX_CALLER_H_

#include <string>

#include "v8/include/v8-forward.h"

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): Firefox reports an error
// that nobody read from runtime.lastError at the line that called the API.
// Chromium reports it when the answer comes, when no script is running, so it
// names only the page.
//
// The line of the add-on's script that is calling an API in the current
// context, a Firefox add-on's, as one more line for the error's console
// message: "\n    at moz-extension://<id>/background.js:9:23". DevTools links
// it, and chrome://extensions reads the error's source and stack from it
// (GetStackTraceFromMessage() in extensions_render_frame_observer.cc). Empty in
// any other context.
std::string FirefoxCaller(v8::Isolate* isolate);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_BINDINGS_FIREFOX_CALLER_H_
