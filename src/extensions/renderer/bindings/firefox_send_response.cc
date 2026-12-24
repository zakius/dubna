// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/bindings/firefox_send_response.h"

#include <cstdint>
#include <string>
#include <tuple>

#include "base/strings/strcat.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_gecko_id.h"
#include "extensions/renderer/bindings/api_binding_util.h"
#include "extensions/renderer/bindings/firefox_schema_view.h"
#include "extensions/renderer/bindings/js_runner.h"
#include "extensions/renderer/console.h"
#include "extensions/renderer/get_script_context.h"
#include "extensions/renderer/script_context.h"
#include "third_party/blink/public/mojom/devtools/console_message.mojom.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-function-callback.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-primitive.h"

namespace extensions {

namespace {

// Where sendResponse() is in the arguments of a listener.
constexpr size_t kSendResponseIndex = 2;

// The elements of the array that a listener's sendResponse() keeps.
enum Element : uint32_t {
  // A Phase.
  kPhase,
  // Chromium's sendResponse(), which all the listeners share. The channel
  // closes when it is collected, so it is dropped once it isn't needed.
  kShared,
  // The answer that waits for the listener to return.
  kAnswer,
  // The name of the event.
  kEventName,
};

enum Phase : int32_t {
  // The listener is running.
  kRunning,
  // It is running and has answered.
  kAnswered,
  // It returned true and hasn't answered.
  kOpen,
  // It returned a promise.
  kPromise,
  // Another call does nothing.
  kDone,
};

v8::Local<v8::Value> StateElement(v8::Local<v8::Context> context,
                                  v8::Local<v8::Array> state,
                                  Element element) {
  return state->Get(context, element).ToLocalChecked();
}

void SetStateElement(v8::Local<v8::Context> context,
                     v8::Local<v8::Array> state,
                     Element element,
                     v8::Local<v8::Value> value) {
  std::ignore = state->CreateDataProperty(context, element, value);
}

Phase GetPhase(v8::Local<v8::Context> context, v8::Local<v8::Array> state) {
  return static_cast<Phase>(
      StateElement(context, state, kPhase).As<v8::Int32>()->Value());
}

void SetPhase(v8::Local<v8::Context> context,
              v8::Local<v8::Array> state,
              Phase phase) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  SetStateElement(context, state, kPhase, v8::Int32::New(isolate, phase));
  if (phase == kPromise || phase == kDone) {
    SetStateElement(context, state, kShared, v8::Undefined(isolate));
    SetStateElement(context, state, kAnswer, v8::Undefined(isolate));
  }
}

// Firefox's warning for a sendResponse() of a listener that returned a promise.
void WarnIgnored(v8::Local<v8::Context> context, v8::Local<v8::Array> state) {
  ScriptContext* script_context = GetScriptContextFromV8Context(context);
  if (!script_context || !script_context->is_valid() ||
      !script_context->extension()) {
    return;
  }
  const Extension& extension = *script_context->extension();
  std::string_view id = GeckoId(*extension.manifest()->value());
  v8::String::Utf8Value event_name(v8::Isolate::GetCurrent(),
                                   StateElement(context, state, kEventName));
  console::AddMessage(
      script_context, blink::mojom::ConsoleMessageLevel::kWarning,
      base::StrCat({"sendResponse() has no effect because the ", *event_name,
                    " handler has already returned a Promise. (extension: ",
                    id.empty() ? std::string_view(extension.id()) : id, ")"}));
}

// A listener's own sendResponse().
void SendResponse(const v8::FunctionCallbackInfo<v8::Value>& info) {
  v8::Isolate* isolate = info.GetIsolate();
  v8::HandleScope handle_scope(isolate);
  v8::Local<v8::Context> context = isolate->GetCurrentContext();
  v8::Local<v8::Array> state = info.DataV2().As<v8::Value>().As<v8::Array>();
  switch (GetPhase(context, state)) {
    case kRunning:
      SetStateElement(context, state, kAnswer, info[0]);
      SetPhase(context, state, kAnswered);
      return;
    case kOpen: {
      v8::Local<v8::Function> shared =
          StateElement(context, state, kShared).As<v8::Function>();
      SetPhase(context, state, kDone);
      v8::Local<v8::Value> args[] = {info[0]};
      // An answer that can't be cloned throws here, in the add-on's code.
      std::ignore = shared->Call(context, v8::Undefined(isolate), 1, args);
      return;
    }
    case kPromise:
      SetPhase(context, state, kDone);
      WarnIgnored(context, state);
      return;
    case kAnswered:
    case kDone:
      return;
  }
}

}  // namespace

FirefoxSendResponse::FirefoxSendResponse(v8::Local<v8::Context> context,
                                         std::string_view event_name,
                                         v8::LocalVector<v8::Value>& args)
    : context_(context), args_(args), own_args_(v8::Isolate::GetCurrent()) {
  // An add-on can also dispatch the event itself, with any arguments.
  if ((event_name != "runtime.onMessage" &&
       event_name != "runtime.onMessageExternal" &&
       event_name != "runtime.onUserScriptMessage") ||
      !firefox_schema_view::IsFirefoxContext(context) ||
      args.size() <= kSendResponseIndex ||
      !args[kSendResponseIndex]->IsFunction()) {
    return;
  }
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Local<v8::Value> no_answer = v8::Undefined(isolate);
  v8::Local<v8::Value> name =
      v8::String::NewFromUtf8(isolate, event_name.data(),
                              v8::NewStringType::kInternalized,
                              static_cast<int>(event_name.size()))
          .ToLocalChecked();
  v8::Local<v8::Value> elements[] = {v8::Int32::New(isolate, kRunning),
                                     args[kSendResponseIndex], no_answer, name};
  v8::Local<v8::Array> state =
      v8::Array::New(isolate, elements, std::size(elements));
  v8::Local<v8::Function> send_response;
  if (!v8::Function::New(context, &SendResponse, state, 1,
                         v8::ConstructorBehavior::kThrow)
           .ToLocal(&send_response)) {
    return;
  }
  for (v8::Local<v8::Value> arg : args) {
    own_args_.push_back(arg);
  }
  own_args_[kSendResponseIndex] = send_response;
  state_ = state;
}

FirefoxSendResponse::~FirefoxSendResponse() = default;

void FirefoxSendResponse::OnReturned(v8::MaybeLocal<v8::Value> maybe_result) {
  // The listener may have torn the context down.
  if (state_.IsEmpty() || !binding::IsContextValid(context_)) {
    return;
  }
  const bool answered = GetPhase(context_, state_) == kAnswered;
  v8::Local<v8::Value> result;
  if (!maybe_result.ToLocal(&result)) {
    // The sender gets the error.
    SetPhase(context_, state_, kDone);
    return;
  }
  if (result->IsPromise()) {
    SetPhase(context_, state_, answered ? kDone : kPromise);
    if (answered) {
      WarnIgnored(context_, state_);
    }
    return;
  }
  if (!answered) {
    SetPhase(context_, state_, result->IsTrue() ? kOpen : kDone);
    return;
  }
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Local<v8::Function> shared =
      StateElement(context_, state_, kShared).As<v8::Function>();
  v8::LocalVector<v8::Value> answer(isolate,
                                    {StateElement(context_, state_, kAnswer)});
  SetPhase(context_, state_, kDone);
  // The console shows the error of an answer that can't be cloned. The other
  // listeners still run.
  v8::TryCatch try_catch(isolate);
  try_catch.SetVerbose(true);
  std::ignore =
      JSRunner::Get(context_)->RunJSFunctionSync(shared, context_, answer);
}

}  // namespace extensions
