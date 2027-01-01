// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/firefox_urls.h"

#include <tuple>

#include "base/memory/stack_allocated.h"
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

// The fields of the APIs' results that hold a URL, a list of URLs, or objects
// with such fields.
constexpr const char* kFields[] = {
    "url",         "pendingUrl",     "favIconUrl", "origin",
    "documentUrl", "documentOrigin", "originUrl",  "initiator",
    "redirectUrl", "pageUrl",        "frameUrl",   "srcUrl",
    "linkUrl",     "tab",            "tabs",       "window",
    "finalUrl",    "referrer",       "optionsUrl", "homepageUrl",
    "icons",       "children",       "urls",       "current",
    "previous",    "theme",          "images",     "theme_frame",
    "additional_backgrounds"};

struct FirefoxPage {
  const char* real;
  const char* shown;
};
// The new tab page's addresses: what a tab gives, what webNavigation gives, and
// Android's, where Firefox has only the home page.
constexpr FirefoxPage kNewTabPages[] = {
    {"chrome://newtab/", "about:newtab"},
    {"chrome://new-tab-page/", "about:newtab"},
    {"chrome-native://newtab/", "about:home"}};

class Shower {
  STACK_ALLOCATED();

 public:
  Shower(v8::Local<v8::Context> context, const std::string& id)
      : isolate_(v8::Isolate::GetCurrent()),
        context_(context),
        keys_(isolate_),
        real_("chrome-extension://" + id),
        shown_("moz-extension://" + id) {
    for (const char* field : kFields) {
      keys_.push_back(gin::StringToSymbol(isolate_, field));
    }
  }

  void Show(v8::Local<v8::Value> value, int depth) {
    // Deep enough for any tree of bookmark folders, and still an end.
    if (!value->IsObject() || depth > 200) {
      return;
    }
    auto object = value.As<v8::Object>();
    if (value->IsArray()) {
      const uint32_t length = value.As<v8::Array>()->Length();
      for (uint32_t i = 0; i < length; ++i) {
        ShowItem(object, v8::Integer::NewFromUnsigned(isolate_, i), depth);
      }
      return;
    }
    for (auto key : keys_) {
      if (object->HasOwnProperty(context_, key).FromMaybe(false)) {
        ShowItem(object, key, depth);
      }
    }
  }

 private:
  void ShowItem(v8::Local<v8::Object> object,
                v8::Local<v8::Value> key,
                int depth) {
    v8::Local<v8::Value> item;
    if (!object->Get(context_, key).ToLocal(&item)) {
      return;
    }
    if (!item->IsString()) {
      Show(item, depth + 1);
      return;
    }
    const std::string real = gin::V8ToString(isolate_, item);
    std::string shown = real;
    Translate(shown, real_, shown_);
    for (const FirefoxPage& page : kNewTabPages) {
      if (real == page.real) {
        shown = page.shown;
      }
    }
    if (shown != real) {
      std::ignore = object->Set(context_, key, gin::StringToV8(isolate_, shown));
    }
  }

  v8::Isolate* const isolate_;
  const v8::Local<v8::Context> context_;
  v8::LocalVector<v8::String> keys_;
  const std::string real_;
  const std::string shown_;
};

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
      !name.starts_with("theme.") &&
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
  Shower shower(context, script_context->extension()->id());
  for (auto value : values) {
    shower.Show(value, 0);
  }
}

}  // namespace extensions
