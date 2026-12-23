// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_API_FIREFOX_STREAM_FILTER_H_
#define EXTENSIONS_RENDERER_API_FIREFOX_STREAM_FILTER_H_

#include <map>
#include <memory>

#include "extensions/renderer/bindings/api_binding_hooks.h"
#include "extensions/renderer/object_backed_native_handler.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-function-callback.h"

namespace extensions {

class APISignature;
class APITypeReferenceMap;
class ScriptContext;

// Firefox add-ons (dubna's webextensions/README.md): Firefox's
// webRequest.filterResponseData(), in the add-on's page. It returns a
// StreamFilter, whose events, state and methods are firefox_stream_filter.js.
// The browser moves the data
// (extensions/browser/api/web_request/firefox_response_filters.h).
//
// Only Firefox add-ons and the browser's own uBlock Origin have the function
// (HasFirefoxResponseFilters()): its feature is in
// firefox_add_on_availability.cc.
APIBindingHooks::RequestResult HandleFirefoxFilterResponseData(
    ScriptContext* script_context,
    const APISignature* signature,
    const v8::LocalVector<v8::Value>& arguments,
    const APITypeReferenceMap& refs);

// firefox_stream_filter.js's natives: the connections of a page's filters to
// the browser. When the page goes away they close, and the browser lets the
// rest of each response through.
class FirefoxStreamFilterNatives : public ObjectBackedNativeHandler {
 public:
  explicit FirefoxStreamFilterNatives(ScriptContext* context);
  FirefoxStreamFilterNatives(const FirefoxStreamFilterNatives&) = delete;
  FirefoxStreamFilterNatives& operator=(const FirefoxStreamFilterNatives&) =
      delete;
  ~FirefoxStreamFilterNatives() override;

  // ObjectBackedNativeHandler:
  void AddRoutes() override;
  void Invalidate() override;

 private:
  class Connection;

  // Connect(requestId, onEvent): connects a filter of the request and returns
  // its number. onEvent(type, detail) gets the "start", "data" (with an
  // ArrayBuffer), "stop" and "error" (with a message) of the browser.
  void Connect(const v8::FunctionCallbackInfo<v8::Value>& args);
  // DataReceived(filter): the filter's listeners get the next data now.
  void DataReceived(const v8::FunctionCallbackInfo<v8::Value>& args);
  // Write(filter, data): returns whether `data` has a type that Firefox takes.
  void Write(const v8::FunctionCallbackInfo<v8::Value>& args);
  // Close(filter) and Disconnect(filter): the filter's last call.
  void Close(const v8::FunctionCallbackInfo<v8::Value>& args);
  void Disconnect(const v8::FunctionCallbackInfo<v8::Value>& args);

  // Null once the browser is done with the filter.
  Connection* GetConnection(const v8::FunctionCallbackInfo<v8::Value>& args);
  void Remove(int filter);

  int last_filter_ = 0;
  std::map<int, std::unique_ptr<Connection>> connections_;
};

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_API_FIREFOX_STREAM_FILTER_H_
