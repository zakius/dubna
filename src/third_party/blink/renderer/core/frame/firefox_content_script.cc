// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "third_party/blink/renderer/core/frame/firefox_content_script.h"

#include "base/compiler_specific.h"
#include "base/containers/heap_array.h"
#include "base/memory/free_deleter.h"
#include "third_party/blink/public/web/web_script_source.h"
#include "third_party/blink/renderer/bindings/core/v8/sanitize_script_errors.h"
#include "third_party/blink/renderer/bindings/core/v8/script_evaluation_result.h"
#include "third_party/blink/renderer/bindings/core/v8/script_promise.h"
#include "third_party/blink/renderer/bindings/core/v8/serialization/serialized_script_value.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_binding_for_core.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_dom_exception.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_initializer.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_script_runner.h"
#include "third_party/blink/renderer/core/dom/dom_exception.h"
#include "third_party/blink/renderer/core/execution_context/execution_context.h"
#include "third_party/blink/renderer/core/script/classic_script.h"
#include "third_party/blink/renderer/platform/bindings/dom_wrapper_world.h"
#include "third_party/blink/renderer/platform/bindings/exception_state.h"
#include "third_party/blink/renderer/platform/bindings/script_state.h"
#include "third_party/blink/renderer/platform/heap/garbage_collected.h"
#include "third_party/blink/renderer/platform/weborigin/firefox_add_ons.h"
#include "third_party/blink/renderer/platform/weborigin/security_origin.h"
#include "third_party/blink/renderer/platform/wtf/text/base64.h"
#include "third_party/blink/renderer/platform/wtf/text/strcat.h"
#include "v8/include/v8-value-serializer.h"

namespace blink {

namespace {

bool Compiles(v8::Isolate* isolate, const String& code) {
  v8::TryCatch try_catch(isolate);
  v8::ScriptCompiler::Source source(V8String(isolate, code));
  return !v8::ScriptCompiler::CompileUnboundScript(isolate, &source).IsEmpty();
}

// Whether `code` has a top-level `let`, `const` or `class` with the name of one
// of Window's own properties that can't be redeclared (its [LegacyUnforgeable]
// ones). A `var` of the same name is then a syntax error.
bool RedeclaresWindowProperty(v8::Isolate* isolate, const String& code) {
  return Compiles(isolate, code) &&
         !Compiles(isolate,
                   StrCat({code, "\n;var window, document, location, top;"}));
}

// `with` is a syntax error in a strict script.
bool IsStrict(v8::Isolate* isolate, const String& code) {
  return !Compiles(isolate, StrCat({code, "\n;with ({}) {}"}));
}

// Runs `source` as it is. What it throws goes to the caller's v8::TryCatch.
v8::Local<v8::Value> RunOrThrow(ScriptState* script_state,
                                const WebScriptSource& source,
                                ExecuteScriptPolicy policy) {
  return ClassicScript::CreateUnspecifiedScript(
             source, SanitizeScriptErrors::kDoNotSanitize,
             source.script_streamer
                 ? source.script_streamer->GetInlineScriptStreamer()
                 : nullptr)
      ->RunScriptOnScriptStateAndReturnValue(
          script_state, policy,
          V8ScriptRunner::RethrowErrorsOption::Rethrow(String()))
      .GetSuccessValueOrEmpty();
}

// Runs `source` for the isolated world, as a block if it redeclares one of
// Window's own properties. What it throws goes to the caller's v8::TryCatch.
v8::Local<v8::Value> RunInSandboxOrThrow(ScriptState* script_state,
                                         const WebScriptSource& source,
                                         ExecuteScriptPolicy policy) {
  v8::Isolate* isolate = script_state->GetIsolate();
  const String code = source.code;
  {
    v8::TryCatch try_catch(isolate);
    v8::Local<v8::Value> value = RunOrThrow(script_state, source, policy);
    if (!try_catch.HasCaught()) {
      return value;
    }
    // The script may have removed its frame before it threw. A script with
    // such a declaration never ran, so running it again can't repeat anything
    // it did. Any other error is the script's own.
    if (!script_state->ContextIsValid() || !try_catch.CanContinue() ||
        !RedeclaresWindowProperty(isolate, code)) {
      try_catch.ReThrow();
      return v8::Local<v8::Value>();
    }
  }

  // "use strict" means nothing inside a block, so it goes before it. The block
  // opens on the script's first line, which keeps the line numbers.
  const char* start = IsStrict(isolate, code) ? "\"use strict\";{" : "{";
  return RunOrThrow(script_state,
                    WebScriptSource(StrCat({start, code, "\n}"}), source.url),
                    policy);
}

// An object without a prototype, so that nothing of the page's is in it: it may
// have made Object.prototype thenable.
v8::Local<v8::Object> OneProperty(v8::Isolate* isolate,
                                  const char* name,
                                  v8::Local<v8::Value> value) {
  v8::Local<v8::Name> names[] = {V8AtomicString(isolate, name)};
  v8::Local<v8::Value> values[] = {value};
  return v8::Object::New(isolate, v8::Null(isolate), names, values, 1);
}

// Without a delegate, V8 takes a DOM object for a plain one and writes {}.
// The default WriteHostObject() refuses it.
class CloneDelegate : public v8::ValueSerializer::Delegate {
 public:
  void ThrowDataCloneError(v8::Local<v8::String> message) override {
    v8::Isolate::GetCurrent()->ThrowException(v8::Exception::Error(message));
  }
  bool HasCustomHostObject(v8::Isolate*) override { return true; }
  v8::Maybe<bool> IsHostObject(v8::Isolate*,
                               v8::Local<v8::Object> object) override {
    return v8::Just(object->IsApiWrapper());
  }
};

v8::Local<v8::Value> UnclonableOutcome(v8::Isolate* isolate) {
  return OneProperty(
      isolate, "error",
      v8::Object::New(isolate, v8::Null(isolate), nullptr, nullptr, 0));
}

// RunFirefoxInjection()'s outcome for the last script's `result`.
v8::Local<v8::Value> ResultOutcome(v8::Isolate* isolate,
                                   v8::Local<v8::Value> result) {
  v8::TryCatch try_catch(isolate);
  scoped_refptr<SerializedScriptValue> clone = SerializedScriptValue::Serialize(
      isolate, result, SerializedScriptValue::SerializeOptions(),
      PassThroughException(isolate));
  if (try_catch.HasCaught()) {
    return UnclonableOutcome(isolate);
  }
  // A Blob or a file handle isn't in the bytes. Chromium's own conversion
  // gives an empty object for it.
  if (result->IsObject() && clone->BlobDataHandles().empty() &&
      clone->FileSystemAccessTokens().empty()) {
    result = OneProperty(isolate, "dubna-structured-clone",
                         V8String(isolate, Base64Encode(clone->GetWireData())));
  }
  return OneProperty(isolate, "result", result);
}

// RunFirefoxInjection()'s {error: ...} for `error`.
v8::Local<v8::Value> ErrorOutcome(ScriptState* script_state,
                                  v8::Local<v8::Value> error) {
  v8::Isolate* isolate = script_state->GetIsolate();
  if (DOMException* exception = V8DOMException::ToWrappable(isolate, error)) {
    v8::Local<v8::Name> names[] = {V8AtomicString(isolate, "name"),
                                   V8AtomicString(isolate, "message")};
    v8::Local<v8::Value> values[] = {V8String(isolate, exception->name()),
                                     V8String(isolate, exception->message())};
    return OneProperty(
        isolate, "error",
        v8::Object::New(isolate, v8::Null(isolate), names, values, 2));
  }

  // The serializer reads the error's properties, whose getters may run script.
  v8::MicrotasksScope microtasks(isolate, ToMicrotaskQueue(script_state),
                                 v8::MicrotasksScope::kDoNotRunMicrotasks);
  v8::TryCatch try_catch(isolate);
  CloneDelegate delegate;
  v8::ValueSerializer serializer(isolate, &delegate);
  serializer.WriteHeader();
  if (!serializer.WriteValue(script_state->GetContext(), error)
           .FromMaybe(false)) {
    return UnclonableOutcome(isolate);
  }
  auto [data, size] = serializer.Release();
  // SAFETY: Release() gives a buffer from realloc() that holds `size` bytes.
  auto bytes = UNSAFE_BUFFERS(
      base::HeapArray<uint8_t, base::FreeDeleter>::FromOwningPointer(data,
                                                                     size));
  v8::Local<v8::Object> outcome =
      OneProperty(isolate, "clone", V8String(isolate, Base64Encode(bytes)));
  v8::Local<v8::Context> context = script_state->GetContext();
  v8::Local<v8::String> message_name = V8AtomicString(isolate, "message");
  v8::Local<v8::Value> message;
  if (error->IsNativeError() &&
      error.As<v8::Object>()->Get(context, message_name).ToLocal(&message) &&
      message->IsString()) {
    outcome->CreateDataProperty(context, message_name, message).Check();
  }
  return OneProperty(isolate, "error", outcome);
}

// Turns what the last script's result settles with into its outcome.
class OutcomeOnSettled final
    : public ThenCallable<IDLAny, OutcomeOnSettled, IDLAny> {
 public:
  explicit OutcomeOnSettled(bool was_fulfilled)
      : was_fulfilled_(was_fulfilled) {}

  ScriptValue React(ScriptState* script_state, ScriptValue value) {
    v8::Isolate* isolate = script_state->GetIsolate();
    return ScriptValue(
        isolate, was_fulfilled_ ? ResultOutcome(isolate, value.V8Value())
                                : ErrorOutcome(script_state, value.V8Value()));
  }

 private:
  const bool was_fulfilled_;
};

}  // namespace

bool IsFirefoxContentScript(const ScriptState& script_state) {
  const DOMWrapperWorld& world = script_state.World();
  const ExecutionContext* context = ExecutionContext::From(&script_state);
  if (!world.IsIsolatedWorld() || !context) {
    return false;
  }
  // DevTools' own worlds have none.
  scoped_refptr<const SecurityOrigin> origin =
      world.IsolatedWorldSecurityOrigin(context->GetAgentClusterID());
  return origin && origin->Protocol() == "chrome-extension" &&
         IsFirefoxAddOn(origin->Host());
}

v8::Local<v8::Value> RunFirefoxContentScript(ScriptState* script_state,
                                             const WebScriptSource& source,
                                             ExecuteScriptPolicy policy) {
  v8::TryCatch try_catch(script_state->GetIsolate());
  v8::Local<v8::Value> value =
      RunInSandboxOrThrow(script_state, source, policy);
  if (try_catch.HasCaught() && script_state->ContextIsValid() &&
      try_catch.CanContinue()) {
    V8Initializer::MessageHandlerInMainThread(try_catch.Message(),
                                              try_catch.Exception());
  }
  return value;
}

v8::LocalVector<v8::Value> RunFirefoxInjection(
    ScriptState* script_state,
    const Vector<WebScriptSource>& sources,
    ExecuteScriptPolicy policy) {
  v8::Isolate* isolate = script_state->GetIsolate();
  v8::LocalVector<v8::Value> outcome(isolate);
  v8::Local<v8::Value> value = v8::Undefined(isolate);
  for (const WebScriptSource& source : sources) {
    v8::TryCatch try_catch(isolate);
    value = source.is_firefox_content_script
                ? RunInSandboxOrThrow(script_state, source, policy)
                : RunOrThrow(script_state, source, policy);
    if (!script_state->ContextIsValid()) {
      return outcome;
    }
    if (try_catch.HasCaught()) {
      if (try_catch.CanContinue()) {
        outcome.push_back(ErrorOutcome(script_state, try_catch.Exception()));
      }
      return outcome;
    }
  }
  // Empty too for a script that didn't run, as when scripts are off.
  if (value.IsEmpty()) {
    return outcome;
  }
  outcome.push_back(
      ToResolvedPromise<IDLAny>(script_state, value)
          .Then(script_state,
                MakeGarbageCollected<OutcomeOnSettled>(/*was_fulfilled=*/true),
                MakeGarbageCollected<OutcomeOnSettled>(/*was_fulfilled=*/false))
          .V8Promise());
  return outcome;
}

}  // namespace blink
