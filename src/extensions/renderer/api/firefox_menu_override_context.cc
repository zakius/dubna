// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/api/firefox_menu_override_context.h"

#include <string>
#include <string_view>

#include "base/check.h"
#include "base/check_op.h"
#include "base/functional/bind.h"
#include "base/location.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/task/single_thread_task_runner.h"
#include "extensions/common/extension.h"
#include "extensions/common/mojom/api_permission_id.mojom-shared.h"
#include "extensions/common/permissions/permissions_data.h"
#include "extensions/renderer/get_script_context.h"
#include "extensions/renderer/script_context.h"
#include "gin/converter.h"
#include "gin/dictionary.h"
#include "third_party/blink/public/web/web_firefox_menu_override.h"
#include "third_party/blink/public/web/web_local_frame.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-function-callback.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-object.h"

namespace extensions {

namespace {

using Kind = blink::mojom::FirefoxMenuOverrideKind;

// The contextOptions of a call. No tab has the ID 0, so it is no tabId.
struct Options {
  bool show_defaults = false;
  std::string context;
  std::string bookmark_id;
  int tab_id = 0;
};

Options ReadOptions(v8::Isolate* isolate, v8::Local<v8::Object> object) {
  gin::Dictionary dictionary(isolate, object);
  // An option that is left out keeps its default.
  Options options;
  dictionary.Get("showDefaults", &options.show_defaults);
  dictionary.Get("context", &options.context);
  dictionary.Get("bookmarkId", &options.bookmark_id);
  dictionary.Get("tabId", &options.tab_id);
  return options;
}

// Firefox's checkValidArg(): the error of `options`, if any, about the
// context `context`, whose ID is the property `id_name`.
std::string ContextError(const Options& options,
                         std::string_view context,
                         std::string_view id_name,
                         bool has_id) {
  if (options.context != context) {
    return has_id ? base::StrCat({"Property \"", id_name,
                                  "\" can only be used with context \"",
                                  context, "\""})
                  : std::string();
  }
  if (options.show_defaults) {
    return base::StrCat(
        {"Property \"showDefaults\" cannot be used with context \"", context,
         "\""});
  }
  if (!has_id) {
    return base::StrCat({"Property \"", id_name,
                         "\" is required for context \"", context, "\""});
  }
  return std::string();
}

std::string PermissionError(const Extension& extension,
                            const Options& options) {
  const PermissionsData& permissions = *extension.permissions_data();
  if (options.context == "tab" &&
      !permissions.HasAPIPermission(mojom::APIPermissionID::kTab)) {
    return "The \"tab\" context requires the \"tabs\" permission.";
  }
  if (options.context == "bookmark" &&
      !permissions.HasAPIPermission(mojom::APIPermissionID::kBookmark)) {
    return "The \"bookmark\" context requires the \"bookmarks\" permission.";
  }
  return std::string();
}

// The first of Firefox's errors for `options`, empty for none.
std::string OptionsError(const Extension& extension, const Options& options) {
  std::string error =
      ContextError(options, "tab", "tabId", options.tab_id != 0);
  if (error.empty()) {
    error = ContextError(options, "bookmark", "bookmarkId",
                         !options.bookmark_id.empty());
  }
  if (error.empty()) {
    error = PermissionError(extension, options);
  }
  return error;
}

void SetOverride(blink::WebLocalFrame& frame, const Options& options) {
  if (options.context == "tab") {
    blink::SetFirefoxMenuOverride(frame, Kind::kTab,
                                  base::NumberToString(options.tab_id));
  } else if (options.context == "bookmark") {
    blink::SetFirefoxMenuOverride(frame, Kind::kBookmark, options.bookmark_id);
  } else {
    blink::SetFirefoxMenuOverride(
        frame, options.show_defaults ? Kind::kItemsAndDefaults : Kind::kItems,
        std::string());
  }
}

}  // namespace

void OverrideFirefoxMenuContext(
    const v8::FunctionCallbackInfo<v8::Value>& args) {
  CHECK_EQ(args.Length(), 1);
  CHECK(args[0]->IsObject());
  v8::Isolate* isolate = args.GetIsolate();
  ScriptContext* page =
      GetScriptContextFromV8ContextChecked(isolate->GetCurrentContext());
  Options options = ReadOptions(isolate, args[0].As<v8::Object>());
  std::string error = OptionsError(*page->extension(), options);
  if (!error.empty()) {
    isolate->ThrowException(
        v8::Exception::Error(gin::StringToV8(isolate, error)));
    return;
  }
  // A worker has no menus.
  if (!page->web_frame()) {
    return;
  }
  SetOverride(*page->web_frame(), options);
  // The menu, if one opens, opens in the task of its contextmenu event.
  base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(&blink::ClearFirefoxMenuOverride));
}

}  // namespace extensions
