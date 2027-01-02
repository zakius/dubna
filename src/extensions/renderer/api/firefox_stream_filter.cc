// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/api/firefox_stream_filter.h"

#include <stdint.h>

#include <iterator>
#include <string>
#include <utility>
#include <vector>

#include "base/compiler_specific.h"
#include "base/containers/span.h"
#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/task/single_thread_task_runner.h"
#include "content/public/renderer/render_frame.h"
#include "extensions/common/extension.h"
#include "extensions/common/mojom/api_permission_id.mojom.h"
#include "extensions/common/mojom/firefox_response_filter.mojom.h"
#include "extensions/common/mojom/frame.mojom.h"
#include "extensions/common/permissions/permissions_data.h"
#include "extensions/renderer/bindings/api_signature.h"
#include "extensions/renderer/bindings/js_runner.h"
#include "extensions/renderer/extension_frame_helper.h"
#include "extensions/renderer/firefox_event_page_idle.h"
#include "extensions/renderer/module_system.h"
#include "extensions/renderer/script_context.h"
#include "gin/converter.h"
#include "mojo/public/cpp/base/big_buffer.h"
#include "mojo/public/cpp/bindings/receiver.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "third_party/blink/public/platform/task_type.h"
#include "v8/include/v8-array-buffer.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-persistent-handle.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-typed-array.h"

namespace extensions {

namespace {

using RequestResult = APIBindingHooks::RequestResult;

RequestResult Throw(v8::Isolate* isolate, const char* message) {
  isolate->ThrowException(
      v8::Exception::Error(gin::StringToV8(isolate, message)));
  return RequestResult(RequestResult::THROWN);
}

}  // namespace

RequestResult HandleFirefoxFilterResponseData(
    ScriptContext* script_context,
    const APISignature* signature,
    const v8::LocalVector<v8::Value>& arguments,
    const APITypeReferenceMap& refs) {
  v8::Local<v8::Context> context = script_context->v8_context();
  APISignature::V8ParseResult parse_result =
      signature->ParseArgumentsToV8(context, arguments, refs);
  if (!parse_result.succeeded()) {
    return RequestResult(std::move(*parse_result.error));
  }

  v8::Isolate* isolate = script_context->isolate();
  const Extension* extension = script_context->extension();
  if (extension->manifest_version() >= 3 &&
      !extension->permissions_data()->HasAPIPermission(
          mojom::APIPermissionID::kWebRequestFilterResponse)) {
    return Throw(isolate,
                 "Missing required \"webRequestFilterResponse\" permission");
  }
  if (IsFirefoxEventPageSuspending(context)) {
    return Throw(isolate,
                 "filterResponseData method call forbidden while background "
                 "extension global is suspending");
  }
  // A service worker, or a frame that is gone.
  if (!script_context->GetRenderFrame()) {
    return Throw(isolate, "filterResponseData() needs an extension page");
  }

  v8::Local<v8::Object> module;
  {
    ModuleSystem::NativesEnabledScope enable_natives(
        script_context->module_system());
    if (!script_context->module_system()
             ->Require("firefoxStreamFilter")
             .ToLocal(&module)) {
      return RequestResult(RequestResult::THROWN);
    }
  }
  v8::Local<v8::Value> create;
  v8::Local<v8::Value> filter;
  v8::Local<v8::Value> args[] = {(*parse_result.arguments)[0]};
  if (!module->Get(context, gin::StringToSymbol(isolate, "createStreamFilter"))
           .ToLocal(&create) ||
      !create->IsFunction() ||
      !JSRunner::Get(context)
           ->RunJSFunctionSync(create.As<v8::Function>(), context, args)
           .ToLocal(&filter)) {
    return RequestResult(RequestResult::THROWN);
  }
  RequestResult result(RequestResult::HANDLED);
  result.return_value = filter;
  return result;
}

class FirefoxStreamFilterNatives::Connection
    : public mojom::FirefoxResponseFilter {
 public:
  Connection(ScriptContext* context,
             v8::Local<v8::Function> on_event,
             const std::string& request_id,
             base::OnceClosure done)
      : context_(context), on_event_(context->isolate(), on_event) {
    content::RenderFrame* frame = context->GetRenderFrame();
    // The events wait while a debugger pauses the page, as its fetches do.
    ExtensionFrameHelper::Get(frame)
        ->GetLocalFrameHost()
        ->AddFirefoxResponseFilter(
            request_id,
            receiver_.BindNewPipeAndPassRemote(
                frame->GetTaskRunner(blink::TaskType::kNetworking)),
            host_.BindNewPipeAndPassReceiver());
    receiver_.set_disconnect_handler(std::move(done));
  }

  mojom::FirefoxResponseFilterHost& host() { return *host_; }

  // mojom::FirefoxResponseFilter:
  void OnStart() override { SendEvent("start", {}); }
  void OnData(mojo_base::BigBuffer data) override {
    v8::Isolate* isolate = context_->isolate();
    v8::HandleScope handle_scope(isolate);
    // An ArrayBuffer is made in the current context.
    v8::Context::Scope context_scope(context_->v8_context());
    v8::Local<v8::ArrayBuffer> buffer =
        v8::ArrayBuffer::New(isolate, data.size());
    // SAFETY: V8 gives the buffer's memory and its size.
    UNSAFE_BUFFERS(
        base::span(static_cast<uint8_t*>(buffer->Data()), buffer->ByteLength()))
        .copy_from(base::span<const uint8_t>(data));
    SendEvent("data", buffer);
  }
  void OnStop() override { SendEvent("stop", {}); }
  void OnError(const std::string& error) override {
    v8::Isolate* isolate = context_->isolate();
    v8::HandleScope handle_scope(isolate);
    SendEvent("error", gin::StringToV8(isolate, error));
  }

 private:
  // May delete this object: a listener may close the filter or the page.
  void SendEvent(const char* type, v8::Local<v8::Value> detail) {
    v8::Isolate* isolate = context_->isolate();
    v8::HandleScope handle_scope(isolate);
    v8::Local<v8::Value> args[] = {
        gin::StringToSymbol(isolate, type),
        detail.IsEmpty() ? v8::Undefined(isolate).As<v8::Value>() : detail};
    context_->SafeCallFunction(on_event_.Get(isolate), std::size(args), args);
  }

  const raw_ptr<ScriptContext> context_;
  const v8::Global<v8::Function> on_event_;
  mojo::Receiver<mojom::FirefoxResponseFilter> receiver_{this};
  mojo::Remote<mojom::FirefoxResponseFilterHost> host_;
};

FirefoxStreamFilterNatives::FirefoxStreamFilterNatives(ScriptContext* context)
    : ObjectBackedNativeHandler(context) {}

FirefoxStreamFilterNatives::~FirefoxStreamFilterNatives() = default;

void FirefoxStreamFilterNatives::AddRoutes() {
  constexpr char kFeature[] = "webRequest.filterResponseData";
  RouteHandlerFunction("Connect", kFeature,
                       base::BindRepeating(&FirefoxStreamFilterNatives::Connect,
                                           base::Unretained(this)));
  RouteHandlerFunction(
      "DataReceived", kFeature,
      base::BindRepeating(&FirefoxStreamFilterNatives::DataReceived,
                          base::Unretained(this)));
  RouteHandlerFunction("Write", kFeature,
                       base::BindRepeating(&FirefoxStreamFilterNatives::Write,
                                           base::Unretained(this)));
  RouteHandlerFunction("Close", kFeature,
                       base::BindRepeating(&FirefoxStreamFilterNatives::Close,
                                           base::Unretained(this)));
  RouteHandlerFunction(
      "Disconnect", kFeature,
      base::BindRepeating(&FirefoxStreamFilterNatives::Disconnect,
                          base::Unretained(this)));
}

void FirefoxStreamFilterNatives::Invalidate() {
  connections_.clear();
  ObjectBackedNativeHandler::Invalidate();
}

void FirefoxStreamFilterNatives::Connect(
    const v8::FunctionCallbackInfo<v8::Value>& args) {
  CHECK_EQ(2, args.Length());
  CHECK(args[0]->IsString());
  CHECK(args[1]->IsFunction());
  const int filter = ++last_filter_;
  connections_[filter] = std::make_unique<Connection>(
      context(), args[1].As<v8::Function>(),
      gin::V8ToString(args.GetIsolate(), args[0]),
      base::BindOnce(&FirefoxStreamFilterNatives::Remove,
                     base::Unretained(this), filter));
  args.GetReturnValue().Set(filter);
}

void FirefoxStreamFilterNatives::DataReceived(
    const v8::FunctionCallbackInfo<v8::Value>& args) {
  if (Connection* connection = GetConnection(args)) {
    connection->host().DataReceived();
  }
}

void FirefoxStreamFilterNatives::Write(
    const v8::FunctionCallbackInfo<v8::Value>& args) {
  CHECK_EQ(2, args.Length());
  std::vector<uint8_t> data;
  if (args[1]->IsArrayBuffer()) {
    v8::Local<v8::ArrayBuffer> buffer = args[1].As<v8::ArrayBuffer>();
    // SAFETY: V8 gives the buffer's memory and its size.
    const auto bytes = UNSAFE_BUFFERS(base::span(
        static_cast<const uint8_t*>(buffer->Data()), buffer->ByteLength()));
    data.assign(bytes.begin(), bytes.end());
  } else if (args[1]->IsUint8Array()) {
    v8::Local<v8::Uint8Array> array = args[1].As<v8::Uint8Array>();
    data.resize(array->ByteLength());
    array->CopyContents(data.data(), data.size());
  } else {
    args.GetReturnValue().Set(false);
    return;
  }
  if (Connection* connection = GetConnection(args)) {
    connection->host().Write(mojo_base::BigBuffer(data));
  }
  args.GetReturnValue().Set(true);
}

void FirefoxStreamFilterNatives::Close(
    const v8::FunctionCallbackInfo<v8::Value>& args) {
  if (Connection* connection = GetConnection(args)) {
    connection->host().Close();
    Remove(args[0].As<v8::Int32>()->Value());
  }
}

void FirefoxStreamFilterNatives::Disconnect(
    const v8::FunctionCallbackInfo<v8::Value>& args) {
  if (Connection* connection = GetConnection(args)) {
    connection->host().Disconnect();
    Remove(args[0].As<v8::Int32>()->Value());
  }
}

FirefoxStreamFilterNatives::Connection*
FirefoxStreamFilterNatives::GetConnection(
    const v8::FunctionCallbackInfo<v8::Value>& args) {
  CHECK_GE(args.Length(), 1);
  CHECK(args[0]->IsInt32());
  const auto connection = connections_.find(args[0].As<v8::Int32>()->Value());
  return connection == connections_.end() ? nullptr : connection->second.get();
}

void FirefoxStreamFilterNatives::Remove(int filter) {
  connections_.erase(filter);
}

}  // namespace extensions
