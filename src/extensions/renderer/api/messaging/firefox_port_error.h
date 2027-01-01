// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_API_MESSAGING_FIREFOX_PORT_ERROR_H_
#define EXTENSIONS_RENDERER_API_MESSAGING_FIREFOX_PORT_ERROR_H_

#include <string>
#include <string_view>

#include "extensions/common/mojom/message_port.mojom-shared.h"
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

// The text of the error that postMessage() throws, on a port of `channel_type`
// in `context`, where Chromium throws `error`. A Firefox add-on gets Firefox's
// for a port that is disconnected, and for a message to a native application
// that is too big; Firefox's limit there is 4 GiB, Chromium's 64 MiB. The
// result may be `error` itself.
std::string_view FirefoxPostMessageError(v8::Local<v8::Context> context,
                                         mojom::ChannelType channel_type,
                                         std::string_view error);

// `error` is why a one-time message of `channel_type`, sent in `context`, got
// no reply. A Firefox add-on's runtime.sendNativeMessage() fails with
// Firefox's text when the application exits without a reply, which isn't an
// error on a port, or replies with something that isn't JSON. Its message to a
// Chrome extension, which Chromium gives none as they serialize messages
// differently, fails as if nothing listened.
void SetFirefoxNoReplyError(v8::Local<v8::Context> context,
                            mojom::ChannelType channel_type,
                            std::string& error);

// `error` is what a one-time message's sender gets from a runtime.onMessage
// listener in `context` that threw, rejected or answered with something that
// can't be cloned. The result is Firefox's text for the errors that Chromium
// words itself, or `error`.
std::string FirefoxListenerError(v8::Local<v8::Context> context,
                                 const std::string& error);

// The error for a sender whose listener in `context` can't answer any more: it
// said that it would, and its promise or sendResponse() was collected. Empty
// for other extensions, whose sender gets undefined.
std::string FirefoxLostAnswerError(v8::Local<v8::Context> context);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_API_MESSAGING_FIREFOX_PORT_ERROR_H_
