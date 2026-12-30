// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/bindings/firefox_script_arguments.h"

#include <cstdint>

#include "base/json/json_writer.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "extensions/renderer/bindings/firefox_schema_view.h"
#include "gin/converter.h"
#include "url/gurl.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-json.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"

namespace extensions {

std::string CopyFirefoxScriptArguments(v8::Local<v8::Context> context,
                                       std::string_view method,
                                       v8::LocalVector<v8::Value>& arguments) {
  if (method != "scripting.executeScript" ||
      !firefox_schema_view::IsFirefoxContext(context) || arguments.empty() ||
      !arguments[0]->IsObject()) {
    return std::string();
  }

  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::TryCatch try_catch(isolate);
  v8::Local<v8::Object> injection = arguments[0].As<v8::Object>();
  v8::Local<v8::String> args_key = gin::StringToSymbol(isolate, "args");
  v8::Local<v8::Value> args;
  // The schema refuses `args` that aren't an array itself.
  if (!injection->Get(context, args_key).ToLocal(&args) || !args->IsArray()) {
    return std::string();
  }
  v8::Local<v8::String> json;
  if (!v8::JSON::Stringify(context, args).ToLocal(&json) ||
      !v8::JSON::Parse(context, json).ToLocal(&args)) {
    return "Unserializable arguments";
  }

  // The add-on's own object stays as it is.
  v8::Local<v8::Object> copy = v8::Object::New(isolate);
  v8::Local<v8::Array> keys;
  if (!injection->GetOwnPropertyNames(context).ToLocal(&keys)) {
    return std::string();
  }
  for (uint32_t i = 0; i < keys->Length(); ++i) {
    v8::Local<v8::Value> key;
    v8::Local<v8::Value> value;
    if (!keys->Get(context, i).ToLocal(&key) ||
        !injection->Get(context, key).ToLocal(&value) ||
        copy->Set(context, key, value).IsNothing()) {
      return std::string();
    }
  }
  if (copy->Set(context, args_key, args).IsNothing()) {
    return std::string();
  }
  arguments[0] = copy;
  return std::string();
}

namespace {

// The choices of manifest.MatchPattern in Firefox's manifest.json. The
// browser still checks the pattern and host permissions at registration.
bool IsManifestMatchPattern(std::string_view pattern) {
  if (pattern == "<all_urls>" || pattern.starts_with("about:") ||
      pattern.starts_with("file:///")) {
    return true;
  }
  size_t end = pattern.find("://");
  if (end == std::string_view::npos) {
    return false;
  }
  auto scheme = pattern.substr(0, end);
  if (scheme != "*" && scheme != "http" && scheme != "https" &&
      scheme != "ws" && scheme != "wss" && scheme != "ftp" &&
      scheme != "file" && scheme != "resource") {
    return false;
  }
  pattern.remove_prefix(end + 3);
  size_t slash = pattern.find('/');
  if (slash == std::string_view::npos) {
    return false;
  }
  auto host = pattern.substr(0, slash);
  if (host == "*") {
    return true;
  }
  if (host.starts_with("*.")) {
    host.remove_prefix(2);
  }
  return !host.empty() && host.find('*') == std::string_view::npos;
}

// Firefox validates manifest.ExtensionURL and unresolvedRelativeUrl before
// resolving a path. Even runtime.getURL() gives an absolute URL.
std::string RegistrationFileError(const base::DictValue& script,
                                  bool scripting,
                                  const std::string& prefix) {
  for (const char* key : {"js", "css"}) {
    const auto* sources = script.FindList(key);
    if (!sources) {
      continue;
    }
    for (size_t i = 0; i < sources->size(); ++i) {
      const auto& source = (*sources)[i];
      const auto* file = scripting ? source.GetIfString()
                                   : source.GetDict().FindString("file");
      if (file && (file->starts_with("//") || GURL(*file).is_valid())) {
        return base::StrCat(
            {"Error processing ", prefix, key, ".", base::NumberToString(i),
             scripting ? "" : ".file", ": String ",
             base::WriteJson(*file).value_or(""), " must be a relative URL"});
      }
    }
  }
  return {};
}

}  // namespace

std::string FirefoxScriptRegistrationError(
    v8::Local<v8::Context> context,
    std::string_view method,
    const base::ListValue& arguments) {
  const bool scripting = method == "scripting.registerContentScripts" ||
                         method == "scripting.updateContentScripts";
  if ((!scripting && method != "contentScripts.register" &&
       method != "userScriptsLegacy.register" &&
       method != "userScripts.register" && method != "userScripts.update") ||
      !firefox_schema_view::IsFirefoxContext(context) || arguments.empty()) {
    return {};
  }

  // Manifest V2 takes one object, Manifest V3 an array of scripts.
  const auto* scripts = arguments[0].GetIfList();
  for (size_t i = 0; i < (scripts ? scripts->size() : 1); ++i) {
    const auto* script = (scripts ? (*scripts)[i] : arguments[0]).GetIfDict();
    if (!script) {
      continue;
    }
    const std::string prefix = scripts ? base::NumberToString(i) + "." : "";
    if (auto error = RegistrationFileError(*script, scripting, prefix);
        !error.empty()) {
      return error;
    }
    // scripting accepts plain strings, checked by the browser instead.
    if (scripting) {
      continue;
    }
    for (const char* key : {"matches", "excludeMatches"}) {
      const auto* patterns = script->FindList(key);
      if (!patterns) {
        continue;
      }
      for (size_t j = 0; j < patterns->size(); ++j) {
        const auto& pattern = (*patterns)[j];
        if (pattern.is_string() && !IsManifestMatchPattern(pattern.GetString())) {
          return base::StrCat(
              {"Error processing ", prefix,
               key, ".", base::NumberToString(j), ": Value ",
               base::WriteJson(pattern).value_or(""),
               " must either: be <all_urls> or match a supported URL pattern"});
        }
      }
    }
  }
  return {};
}

}  // namespace extensions
