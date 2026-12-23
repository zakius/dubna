// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/bindings/firefox_action_tab_ids.h"

#include <cmath>
#include <cstdint>
#include <limits>
#include <string>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/values.h"
#include "extensions/renderer/bindings/api_binding_types.h"
#include "extensions/renderer/bindings/api_request_handler.h"
#include "extensions/renderer/bindings/api_signature.h"
#include "extensions/renderer/bindings/firefox_schema_view.h"
#include "gin/arguments.h"
#include "gin/converter.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-promise.h"
#include "v8/include/v8-value.h"

namespace extensions {

namespace {

// Number.MAX_SAFE_INTEGER. Firefox's schemas refuse a larger integer as out
// of range, before the call looks for the tab.
constexpr double kMaxSafeInteger = 9007199254740991.0;

// Whether `method` is an action's or the sidebar's: each of their calls takes a
// tab ID as its first argument, or as that argument's tabId, if it takes one.
bool IsActionCall(std::string_view method) {
  std::string_view api = method.substr(0, method.find('.'));
  return api == "action" || api == "browserAction" || api == "pageAction" ||
         api == "sidebarAction";
}

// The tab ID among an action call's `arguments`, empty if it has none.
v8::Local<v8::Value> FindTabId(v8::Local<v8::Context> context,
                               const v8::LocalVector<v8::Value>& arguments) {
  if (arguments.empty()) {
    return v8::Local<v8::Value>();
  }
  v8::Local<v8::Value> first = arguments[0];
  if (first->IsNumber()) {
    return first;
  }
  if (!first->IsObject() || first->IsFunction() || first->IsArray()) {
    return v8::Local<v8::Value>();
  }
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  // What a getter throws stays here; the schema reads tabId again and throws
  // it from the call.
  v8::TryCatch try_catch(isolate);
  v8::Local<v8::Value> tab_id;
  if (!first.As<v8::Object>()
           ->Get(context, gin::StringToSymbol(isolate, "tabId"))
           .ToLocal(&tab_id)) {
    return v8::Local<v8::Value>();
  }
  return tab_id;
}

}  // namespace

bool RefuseFirefoxActionTabId(v8::Local<v8::Context> context,
                              std::string_view method,
                              const APISignature& signature,
                              const v8::LocalVector<v8::Value>& arguments,
                              APIRequestHandler& request_handler,
                              gin::Arguments& call) {
  if (!IsActionCall(method) ||
      !firefox_schema_view::IsFirefoxContext(context)) {
    return false;
  }
  v8::Local<v8::Value> tab_id = FindTabId(context, arguments);
  if (tab_id.IsEmpty() || !tab_id->IsNumber()) {
    return false;
  }
  // An ID that fits in 32 bits goes to the browser. A number that Firefox's
  // schema refuses (a fraction, too large, NaN) keeps the schema's error.
  double id = tab_id.As<v8::Number>()->Value();
  if (!(id > std::numeric_limits<int32_t>::max() && id <= kMaxSafeInteger &&
        id == std::floor(id))) {
    return false;
  }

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
  request_handler.CompleteRequest(
      request.request_id, base::ListValue(),
      base::StrCat({"Invalid tab ID: ",
                    base::NumberToString(static_cast<int64_t>(id))}));
  if (!request.promise.IsEmpty()) {
    call.Return(request.promise);
  }
  return true;
}

}  // namespace extensions
