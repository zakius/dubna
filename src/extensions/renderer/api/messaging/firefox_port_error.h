// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_API_MESSAGING_FIREFOX_PORT_ERROR_H_
#define EXTENSIONS_RENDERER_API_MESSAGING_FIREFOX_PORT_ERROR_H_

#include <string_view>

#include "v8/include/v8-forward.h"

namespace extensions {

class ScriptContext;

// Firefox add-ons (dubna's webextensions/README.md): sets the `error` property
// of `port`, a runtime.Port in `script_context`, if that is a Firefox add-on's:
// an Error with the message `error`, why the browser closed the port, or null
// when `error` is empty or is no error in Firefox. Firefox's port has it from
// the start, null until a disconnect with an error (ExtensionChild.sys.mjs'
// Port). Chromium gives the reason only as runtime.lastError during
// onDisconnect. The current context must be `script_context`'s.
void SetFirefoxPortError(ScriptContext* script_context,
                         v8::Local<v8::Object> port,
                         std::string_view error);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_API_MESSAGING_FIREFOX_PORT_ERROR_H_
