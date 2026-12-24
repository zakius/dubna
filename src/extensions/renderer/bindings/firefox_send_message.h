// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_BINDINGS_FIREFOX_SEND_MESSAGE_H_
#define EXTENSIONS_RENDERER_BINDINGS_FIREFOX_SEND_MESSAGE_H_

#include <string>
#include <string_view>

#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): runtime.sendMessage()
// takes an extension ID, a message, options and a callback, and only the
// message is required. Of two arguments, Firefox takes the first for the
// message when the second can be options: null, undefined or {}. Chromium
// takes a string there for an extension's ID, and refuses it.
//
// When `method` ("runtime.sendMessage") in `context`, a Firefox add-on's, is
// that one, this puts all four in `arguments`, null for each one left out.
// Returns Firefox's error for wrong arguments; otherwise empty.
std::string TakeFirefoxSendMessageArguments(
    v8::Local<v8::Context> context,
    std::string_view method,
    v8::LocalVector<v8::Value>& arguments);

// `error` is why Chromium's bindings refused a call in `context`. When they
// couldn't clone the message of a Firefox add-on's sendMessage(), returns
// DataCloneError's text, for a rejected promise; otherwise empty.
std::string FirefoxCloneError(v8::Local<v8::Context> context,
                              std::string_view error);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_BINDINGS_FIREFOX_SEND_MESSAGE_H_
