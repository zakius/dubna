// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/bindings/firefox_command_shortcuts.h"

#include "base/strings/strcat.h"
#include "extensions/common/firefox_commands.h"
#include "extensions/renderer/bindings/firefox_schema_view.h"
#include "gin/converter.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-value.h"

namespace extensions {

std::string FirefoxCommandShortcutError(
    v8::Local<v8::Context> context,
    std::string_view method,
    const v8::LocalVector<v8::Value>& arguments) {
  if (method != "commands.update" ||
      !firefox_schema_view::IsFirefoxContext(context) || arguments.empty() ||
      !arguments[0]->IsObject()) {
    return std::string();
  }
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  // What a getter throws stays here; the schema reads the shortcut again and
  // throws it from the call.
  v8::TryCatch try_catch(isolate);
  v8::Local<v8::Value> value;
  if (!arguments[0]
           .As<v8::Object>()
           ->Get(context, gin::StringToSymbol(isolate, "shortcut"))
           .ToLocal(&value) ||
      !value->IsString()) {
    return std::string();
  }
  std::string shortcut = gin::V8ToString(isolate, value);
  if (shortcut.empty()) {
    return std::string();
  }
  std::string error =
      FirefoxShortcutError(shortcut, FirefoxShortcutSource::kUpdate);
  if (error.empty()) {
    return std::string();
  }
  return base::StrCat({"Type error for parameter detail (Error processing "
                       "shortcut: ",
                       error, ") for commands.update."});
}

}  // namespace extensions
