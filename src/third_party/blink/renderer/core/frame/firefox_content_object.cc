// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "third_party/blink/renderer/core/frame/firefox_content_object.h"

#include <tuple>

#include "base/auto_reset.h"
#include "third_party/blink/public/web/web_firefox_content_object.h"
#include "third_party/blink/renderer/platform/bindings/v8_binding.h"
#include "third_party/blink/renderer/platform/bindings/v8_throw_exception.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-function-callback.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-object.h"

namespace blink {
namespace {

// Workers ask IsFirefoxPageRequest() too, each on its own thread.
constinit thread_local bool is_page_request = false;

v8::LocalVector<v8::Value> Arguments(
    const v8::FunctionCallbackInfo<v8::Value>& info) {
  v8::LocalVector<v8::Value> arguments(info.GetIsolate());
  for (int i = 0; i < info.Length(); ++i) {
    arguments.push_back(info[i]);
  }
  return arguments;
}

// content.fetch(). The callback's data is the context's own fetch().
void Fetch(const v8::FunctionCallbackInfo<v8::Value>& info) {
  v8::Local<v8::Context> context = info.GetIsolate()->GetCurrentContext();
  v8::LocalVector<v8::Value> arguments = Arguments(info);
  const base::AutoReset<bool> page_request(&is_page_request, true);
  v8::Local<v8::Value> promise;
  if (info.DataV2()
          .As<v8::Value>()
          .As<v8::Function>()
          ->Call(context, context->Global(),
                 static_cast<int>(arguments.size()), arguments.data())
          .ToLocal(&promise)) {
    info.GetReturnValue().Set(promise);
  }
}

// new content.XMLHttpRequest() and new content.WebSocket(). The callback's data
// is the context's own constructor, which reads the world once, in here.
void Construct(const v8::FunctionCallbackInfo<v8::Value>& info) {
  if (!info.IsConstructCall()) {
    V8ThrowException::ThrowTypeError(
        info.GetIsolate(), "Please use the 'new' operator, this DOM object "
                           "constructor cannot be called as a function.");
    return;
  }
  v8::Local<v8::Context> context = info.GetIsolate()->GetCurrentContext();
  v8::LocalVector<v8::Value> arguments = Arguments(info);
  const base::AutoReset<bool> page_request(&is_page_request, true);
  v8::Local<v8::Object> object;
  if (info.DataV2()
          .As<v8::Value>()
          .As<v8::Function>()
          ->NewInstance(context, static_cast<int>(arguments.size()),
                        arguments.data())
          .ToLocal(&object)) {
    info.GetReturnValue().Set(object);
  }
}

// The context's own function `name`, or an empty handle.
v8::Local<v8::Function> OwnFunction(v8::Local<v8::Context> context,
                                    const char* name) {
  v8::Local<v8::Value> value;
  if (!context->Global()
           ->Get(context, V8AtomicString(v8::Isolate::GetCurrent(), name))
           .ToLocal(&value) ||
      !value->IsFunction()) {
    return v8::Local<v8::Function>();
  }
  return value.As<v8::Function>();
}

void AddFetch(v8::Local<v8::Context> context, v8::Local<v8::Object> content) {
  v8::Local<v8::String> name =
      V8AtomicString(v8::Isolate::GetCurrent(), "fetch");
  v8::Local<v8::Function> own = OwnFunction(context, "fetch");
  v8::Local<v8::Function> fetch;
  if (own.IsEmpty() ||
      !v8::Function::New(context, &Fetch, own, /*length=*/1,
                         v8::ConstructorBehavior::kThrow)
           .ToLocal(&fetch)) {
    return;
  }
  fetch->SetName(name);
  std::ignore = content->CreateDataProperty(context, name, fetch);
}

void AddConstructor(v8::Local<v8::Context> context,
                    v8::Local<v8::Object> content,
                    const char* constructor_name) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Local<v8::String> name = V8AtomicString(isolate, constructor_name);
  v8::Local<v8::String> prototype_name = V8AtomicString(isolate, "prototype");
  v8::Local<v8::Function> own = OwnFunction(context, constructor_name);
  v8::Local<v8::Value> prototype;
  v8::Local<v8::Function> constructor;
  if (own.IsEmpty() ||
      !own->Get(context, prototype_name).ToLocal(&prototype) ||
      !v8::Function::New(context, &Construct, own).ToLocal(&constructor)) {
    return;
  }
  constructor->SetName(name);
  // For `instanceof`, and for constants such as XMLHttpRequest.DONE.
  std::ignore = constructor->Set(context, prototype_name, prototype);
  std::ignore = constructor->SetPrototype(context, own);
  std::ignore = content->CreateDataProperty(context, name, constructor);
}

}  // namespace

bool IsFirefoxPageRequest() {
  return is_page_request;
}

void AddFirefoxContentObject(v8::Local<v8::Context> context) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::HandleScope handle_scope(isolate);
  v8::Context::Scope context_scope(context);
  v8::Local<v8::Object> content = v8::Object::New(isolate);
  AddFetch(context, content);
  AddConstructor(context, content, "XMLHttpRequest");
  AddConstructor(context, content, "WebSocket");
  std::ignore = context->Global()->CreateDataProperty(
      context, V8AtomicString(isolate, "content"), content);
}

}  // namespace blink
