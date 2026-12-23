// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "third_party/blink/renderer/core/frame/firefox_content_script.h"

#include "third_party/blink/public/web/web_script_source.h"
#include "third_party/blink/renderer/bindings/core/v8/sanitize_script_errors.h"
#include "third_party/blink/renderer/bindings/core/v8/script_evaluation_result.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_initializer.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_script_runner.h"
#include "third_party/blink/renderer/core/script/classic_script.h"
#include "third_party/blink/renderer/platform/bindings/script_state.h"
#include "third_party/blink/renderer/platform/wtf/text/strcat.h"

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

}  // namespace

v8::Local<v8::Value> RunFirefoxContentScript(ScriptState* script_state,
                                             const WebScriptSource& source,
                                             ExecuteScriptPolicy policy) {
  v8::Isolate* isolate = script_state->GetIsolate();
  const String code = source.code;
  {
    v8::TryCatch try_catch(isolate);
    ScriptEvaluationResult result =
        ClassicScript::CreateUnspecifiedScript(
            source, SanitizeScriptErrors::kDoNotSanitize,
            source.script_streamer
                ? source.script_streamer->GetInlineScriptStreamer()
                : nullptr)
            ->RunScriptOnScriptStateAndReturnValue(
                script_state, policy,
                V8ScriptRunner::RethrowErrorsOption::Rethrow(String()));
    if (result.GetResultType() !=
        ScriptEvaluationResult::ResultType::kException) {
      return result.GetSuccessValueOrEmpty();
    }
    // The script may have removed its frame before it threw.
    if (!script_state->ContextIsValid() || !try_catch.CanContinue()) {
      return v8::Local<v8::Value>();
    }
    // A script with such a declaration never ran, so running it again can't
    // repeat anything it did. Any other error is the script's own.
    if (!RedeclaresWindowProperty(isolate, code)) {
      V8Initializer::MessageHandlerInMainThread(try_catch.Message(),
                                                try_catch.Exception());
      return v8::Local<v8::Value>();
    }
  }

  // "use strict" means nothing inside a block, so it goes before it. The block
  // opens on the script's first line, which keeps the line numbers.
  const char* start = IsStrict(isolate, code) ? "\"use strict\";{" : "{";
  return ClassicScript::CreateUnspecifiedScript(
             WebScriptSource(StrCat({start, code, "\n}"}), source.url),
             SanitizeScriptErrors::kDoNotSanitize)
      ->RunScriptOnScriptStateAndReturnValue(script_state, policy)
      .GetSuccessValueOrEmpty();
}

}  // namespace blink
