// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/bindings/firefox_refused_call.h"

#include <utility>

#include "base/values.h"
#include "extensions/renderer/bindings/api_binding_types.h"
#include "extensions/renderer/bindings/api_request_handler.h"
#include "extensions/renderer/bindings/api_signature.h"
#include "gin/arguments.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-promise.h"

namespace extensions {

void RefuseFirefoxCall(v8::Local<v8::Context> context,
                       const APISignature& signature,
                       const v8::LocalVector<v8::Value>& arguments,
                       std::string error,
                       APIRequestHandler& request_handler,
                       gin::Arguments& call) {
  bool has_callback = !arguments.empty() && arguments.back()->IsFunction();
  binding::AsyncResponseType async_type = binding::AsyncResponseType::kNone;
  if (signature.returns_async()) {
    async_type = signature.returns_async()->GetAsyncResponseType(has_callback);
  }
  v8::Local<v8::Function> callback;
  if (async_type == binding::AsyncResponseType::kCallback) {
    callback = arguments.back().As<v8::Function>();
  }
  APIRequestHandler::RequestDetails request = request_handler.AddPendingRequest(
      context, async_type, callback, binding::ResultModifierFunction());
  request_handler.CompleteRequest(request.request_id, base::ListValue(),
                                  std::move(error));
  if (!request.promise.IsEmpty()) {
    call.Return(request.promise);
  }
}

}  // namespace extensions
