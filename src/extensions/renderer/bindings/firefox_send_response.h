// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_BINDINGS_FIREFOX_SEND_RESPONSE_H_
#define EXTENSIONS_RENDERER_BINDINGS_FIREFOX_SEND_RESPONSE_H_

#include <string_view>

#include "base/memory/raw_ref.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): in Firefox each listener
// of runtime.onMessage and onMessageExternal has a sendResponse() of its own,
// and what the listener returns decides what it does. After `true` it answers
// whenever it is called. After a promise it does nothing and the console says
// so, since the promise is the answer. After anything else it answers only if
// it was called before the listener returned. In Chromium the listeners share
// one function, which answers as long as any of them may.
//
// This is one call of one listener, on the stack.
class FirefoxSendResponse {
 public:
  // The listener of the event `event_name` in `context` is about to run with
  // `args`. For other events and extensions it runs with `args` as they are.
  FirefoxSendResponse(v8::Local<v8::Context> context,
                      std::string_view event_name,
                      v8::LocalVector<v8::Value>& args);
  FirefoxSendResponse(const FirefoxSendResponse&) = delete;
  FirefoxSendResponse& operator=(const FirefoxSendResponse&) = delete;
  ~FirefoxSendResponse();

  // What the listener gets.
  v8::LocalVector<v8::Value>& args() {
    return state_.IsEmpty() ? *args_ : own_args_;
  }

  // The listener returned `result`, which is empty if it threw. An answer that
  // waited for this is sent now, which may run the add-on's code: the context
  // may be invalid after this.
  void OnReturned(v8::MaybeLocal<v8::Value> result);

 private:
  v8::Local<v8::Context> context_;
  const raw_ref<v8::LocalVector<v8::Value>> args_;
  v8::LocalVector<v8::Value> own_args_;
  // What the listener's sendResponse() keeps (firefox_send_response.cc). Empty
  // when the listener gets `args_`.
  v8::Local<v8::Array> state_;
};

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_BINDINGS_FIREFOX_SEND_RESPONSE_H_
