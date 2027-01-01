// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/bindings/firefox_caller.h"

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "extensions/renderer/bindings/firefox_schema_view.h"
#include "gin/converter.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-debug.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-primitive.h"

namespace extensions {

std::string FirefoxCaller(v8::Isolate* isolate) {
  if (!isolate->InContext() ||
      !firefox_schema_view::IsFirefoxContext(isolate->GetCurrentContext())) {
    return std::string();
  }
  // Chromium's own binding scripts may be above the add-on's.
  constexpr int kMostFrames = 10;
  v8::Local<v8::StackTrace> stack =
      v8::StackTrace::CurrentStackTrace(isolate, kMostFrames);
  for (int i = 0; i < stack->GetFrameCount(); ++i) {
    v8::Local<v8::StackFrame> frame = stack->GetFrame(isolate, i);
    v8::Local<v8::String> script = frame->GetScriptName();
    if (script.IsEmpty()) {
      continue;
    }
    const std::string name = gin::V8ToString(isolate, script);
    if (name.empty() || name.starts_with("extensions::")) {
      continue;
    }
    return base::StrCat({"\n    at ", name, ":",
                         base::NumberToString(frame->GetLineNumber()), ":",
                         base::NumberToString(frame->GetColumn())});
  }
  return std::string();
}

}  // namespace extensions
