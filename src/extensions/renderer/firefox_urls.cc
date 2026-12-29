// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/firefox_urls.h"

#include <tuple>

#include "base/strings/utf_string_conversions.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/renderer/bindings/firefox_schema_view.h"
#include "extensions/renderer/get_script_context.h"
#include "extensions/renderer/renderer_extension_registry.h"
#include "extensions/renderer/script_context.h"
#include "gin/converter.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-object.h"

namespace extensions {
namespace {

// Match an exact origin or an absolute path on it. Never rewrite a host
// prefix, an embedded URL, or user data in messages, storage or scripts.
void Translate(std::string& value,
               std::string_view from,
               std::string_view to) {
  if (value.starts_with("blob:")) {
    std::string inner = value.substr(5);
    if (inner.starts_with(from)) {
      Translate(inner, from, to);
      value = "blob:" + inner;
    }
    return;
  }
  if (value.starts_with(from) &&
      (value.size() == from.size() || value[from.size()] == '/')) {
    value.replace(0, from.size(), to);
  }
}

void Resolve(base::Value& value, const std::string& id) {
  if (value.is_string()) {
    Translate(value.GetString(), "moz-extension://" + id,
              "chrome-extension://" + id);
  } else if (value.is_list()) {
    for (auto& item : value.GetList()) {
      if (item.is_string()) {
        Resolve(item, id);
      }
    }
  }
}

void Show(v8::Local<v8::Context> context,
          v8::Local<v8::Value> value,
          const std::string& id,
          int depth) {
  // Deep enough for any tree of bookmark folders, and still an end.
  if (!value->IsObject() || depth > 200) {
    return;
  }
  if (value->IsArray()) {
    auto array = value.As<v8::Array>();
    for (uint32_t i = 0; i < array->Length(); ++i) {
      v8::Local<v8::Value> item;
      if (array->Get(context, i).ToLocal(&item)) {
        Show(context, item, id, depth + 1);
      }
    }
    return;
  }
  auto object = value.As<v8::Object>();
  auto* isolate = v8::Isolate::GetCurrent();
  for (const char* field : {"url", "pendingUrl", "favIconUrl", "origin",
                            "documentUrl", "documentOrigin", "originUrl",
                            "initiator", "redirectUrl", "pageUrl", "frameUrl",
                            "srcUrl", "linkUrl", "tab", "tabs", "window",
                            "finalUrl", "referrer", "optionsUrl", "homepageUrl",
                            "icons", "children", "urls", "current", "previous"}) {
    auto key = gin::StringToSymbol(isolate, field);
    v8::Local<v8::Value> item;
    if (!object->HasOwnProperty(context, key).FromMaybe(false) ||
        !object->Get(context, key).ToLocal(&item)) {
      continue;
    }
    if (item->IsObject()) {
      Show(context, item, id, depth + 1);
    } else if (item->IsString()) {
      std::string url = gin::V8ToString(isolate, item);
      if (url.starts_with("chrome-extension://") ||
          url.starts_with("blob:chrome-extension://")) {
        Translate(url, "chrome-extension://" + id, "moz-extension://" + id);
        std::ignore = object->CreateDataProperty(context, key,
                                                  gin::StringToV8(isolate, url));
      }
    }
  }
}

}  // namespace

std::u16string FirefoxConsoleSource(const std::u16string& source) {
  if (!source.starts_with(u"moz-extension://")) {
    return source;
  }
  std::u16string real = u"chrome" + source.substr(3);
  auto extension = RendererExtensionRegistry::Get()
                       ->GetRefCountedExtensionOrAppByURL(GURL(real));
  if (extension && IsFirefoxAddOn(*extension) &&
      real.starts_with(base::UTF8ToUTF16(extension->url().spec()))) {
    return real;
  }
  return source;
}

std::string FirefoxSenderURL(const ScriptContext& context, std::string url) {
  const Extension* extension = context.extension();
  if (extension && IsFirefoxAddOn(*extension)) {
    Translate(url, "chrome-extension://" + extension->id(),
              "moz-extension://" + extension->id());
  }
  return url;
}

void ResolveFirefoxURLs(const ScriptContext& context,
                        std::string_view method,
                        base::ListValue& args) {
  const Extension* extension = context.extension();
  if (!extension || !IsFirefoxAddOn(*extension)) {
    return;
  }
  // These arguments have already passed the API signature parser. Convert
  // only URL slots, before the browser applies its ordinary permission checks.
  for (auto& arg : args) {
    auto* dict = arg.GetIfDict();
    if (!dict) {
      continue;
    }
    if (method == "tabs.executeScript" || method == "tabs.insertCSS" ||
        method == "tabs.removeCSS") {
      if (auto* file = dict->Find("file")) {
        Resolve(*file, extension->id());
      }
    }
    if (method == "scripting.executeScript" || method == "scripting.insertCSS" ||
        method == "scripting.removeCSS") {
      if (auto* files = dict->Find("files")) {
        Resolve(*files, extension->id());
      }
    }
    if (method == "tabs.query") {
      auto resolve = [&](base::Value& pattern) {
        if (pattern.is_string()) {
          pattern.GetString() = firefox_schema_view::ResolvePattern(
              pattern.GetString(), extension->id());
        }
      };
      if (auto* url = dict->Find("url")) {
        if (url->is_list()) {
          for (auto& pattern : url->GetList()) {
            resolve(pattern);
          }
        } else {
          resolve(*url);
        }
      }
    }
    if (method == "tabs.create" || method == "tabs.update" ||
        method == "windows.create" ||
        method == "downloads.download" || method == "downloads.search" ||
        method == "bookmarks.create" || method == "bookmarks.update" ||
        method == "bookmarks.search" || method == "history.addUrl" ||
        method == "history.deleteUrl" || method == "history.getVisits" ||
        method == "sidebarAction.setPanel" ||
        method == "action.setPopup" || method == "browserAction.setPopup" ||
        method == "pageAction.setPopup" || method == "runtime.getContexts" ||
        method == "declarativeNetRequest.testMatchOutcome" ||
        method == "webRequestInternal.eventHandled") {
      for (const char* field : {"url", "popup", "panel", "documentUrls",
                                "documentOrigins", "redirectUrl", "initiator",
                                "topLevelFrameUrl", "finalUrl"}) {
        if (auto* value = dict->Find(field)) {
          Resolve(*value, extension->id());
        }
      }
    }
  }
}

void ShowFirefoxURLs(v8::Local<v8::Context> context,
                     std::string_view name,
                     const v8::LocalVector<v8::Value>& values) {
  // webRequest uses the original URL to match listeners in the renderer.
  // firefox_web_request.js converts only the copy delivered to each listener.
  if (!name.starts_with("tabs.") && !name.starts_with("windows.") &&
      !name.starts_with("sessions.") && !name.starts_with("webNavigation.") &&
      !name.starts_with("downloads.") && !name.starts_with("management.") &&
      !name.starts_with("history.") && !name.starts_with("bookmarks.") &&
      name != "commands.onCommand" && name != "runtime.getContexts" &&
      name != "contextMenus.onClicked" && name != "contextMenus.onShown" &&
      name != "action.onClicked" && name != "browserAction.onClicked" &&
      name != "pageAction.onClicked") {
    return;
  }
  if (name == "tabs.sendMessage" || name == "tabs.sendRequest" ||
      name == "tabs.executeScript") {
    return;
  }
  const auto* script_context = GetScriptContextFromV8Context(context);
  if (!script_context || !script_context->extension()) {
    return;
  }
  for (auto value : values) {
    Show(context, value, script_context->extension()->id(), 0);
  }
}

}  // namespace extensions
