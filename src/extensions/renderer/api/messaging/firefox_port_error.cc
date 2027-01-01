// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/api/messaging/firefox_port_error.h"

#include <tuple>

#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/renderer/bindings/firefox_schema_view.h"
#include "extensions/renderer/script_context.h"
#include "gin/converter.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"

namespace extensions {

namespace {

// Reasons that only Chromium calls errors: in Firefox a native application's
// exit and the other page's leaving are normal ends, with a null error. They
// are the browser's kNativeHostExited (native_message_host.cc) and
// kClosedWhenPageEntersBFCache (extension_message_port.cc), which the renderer
// can't include.
constexpr std::string_view kNativeHostExited = "Native host has exited.";
constexpr std::string_view kClosedWhenPageEntersBFCache =
    "The page keeping the extension port is moved into back/forward cache, so "
    "the message channel is closed.";

// What GinPort::PostMessageHandler() (gin_port.cc) and MessageFromV8()
// (messaging_util.cc) throw.
constexpr std::string_view kDisconnectedPort =
    "Attempting to use a disconnected port object";
constexpr std::string_view kMessageTooBig =
    "Message exceeded maximum allowed size of 64MiB.";

// What one_time_message_handler.cc sends for an error without a message, and
// MessageFromV8() for an answer that can't be cloned.
constexpr std::string_view kRejectedWithoutError =
    "A runtime.onMessage listener's promise rejected without an Error";
constexpr std::string_view kThrownWithoutError =
    "Error message from listener couldn't be parsed or was empty.";
constexpr std::string_view kCouldNotSerialize = "Could not serialize message.";

// messaging_util.cc's kErrorMalformedJSONMessage.
constexpr std::string_view kMalformedJson =
    "The sender sent an invalid JSON message; message ignored.";

// message_service.cc's kReceivingEndIncompatibleMessageSerializationFormat.
constexpr std::string_view kOtherSerialization =
    "Could not establish connection. Receiving end uses different message "
    "serialization format.";

// The same text in both browsers.
constexpr std::string_view kNobodyListens =
    "Could not establish connection. Receiving end does not exist.";

}  // namespace

void SetFirefoxPortError(ScriptContext* script_context,
                         v8::Local<v8::Object> port,
                         std::string_view error) {
  const Extension* extension = script_context->extension();
  if (!extension || !IsFirefoxAddOn(*extension)) {
    return;
  }
  v8::Isolate* isolate = script_context->isolate();
  v8::Local<v8::Value> value = v8::Null(isolate);
  if (error == kOtherSerialization) {
    error = kNobodyListens;
  }
  if (!error.empty() && error != kNativeHostExited &&
      error != kClosedWhenPageEntersBFCache) {
    value = v8::Exception::Error(gin::StringToV8(isolate, error));
  }
  std::ignore =
      port->CreateDataProperty(script_context->v8_context(),
                               gin::StringToSymbol(isolate, "error"), value);
}

std::string_view FirefoxPostMessageError(v8::Local<v8::Context> context,
                                         mojom::ChannelType channel_type,
                                         std::string_view error) {
  if (!firefox_schema_view::IsFirefoxContext(context)) {
    return error;
  }
  if (error == kDisconnectedPort) {
    return "Attempt to postMessage on disconnected port";
  }
  if (channel_type == mojom::ChannelType::kNative && error == kMessageTooBig) {
    return "Write too big";
  }
  return error;
}

void SetFirefoxNoReplyError(v8::Local<v8::Context> context,
                            mojom::ChannelType channel_type,
                            std::string& error) {
  if (!firefox_schema_view::IsFirefoxContext(context)) {
    return;
  }
  if (channel_type == mojom::ChannelType::kNative &&
      (error == kNativeHostExited || error == kMalformedJson)) {
    error = "An unexpected error occurred";
  } else if (error == kOtherSerialization) {
    error = kNobodyListens;
  }
}

std::string FirefoxListenerError(v8::Local<v8::Context> context,
                                 const std::string& error) {
  if (!firefox_schema_view::IsFirefoxContext(context)) {
    return error;
  }
  if (error == kRejectedWithoutError || error == kThrownWithoutError) {
    return "An unexpected error occurred";
  }
  // Firefox ignores such an answer, as if nothing had listened.
  if (error == kCouldNotSerialize) {
    return std::string(kNobodyListens);
  }
  return error;
}

std::string FirefoxLostAnswerError(v8::Local<v8::Context> context) {
  return firefox_schema_view::IsFirefoxContext(context)
             ? "Promised response from onMessage listener went out of scope"
             : std::string();
}

}  // namespace extensions
