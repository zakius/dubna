// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/bindings/firefox_schema_view.h"

#include <algorithm>
#include <utility>

#include "extensions/renderer/bindings/firefox_cookie_partition_keys.h"
#include "extensions/renderer/bindings/firefox_document_ids.h"
#include "extensions/renderer/bindings/firefox_scripting_results.h"
#include "extensions/renderer/bindings/firefox_storage_clone.h"

namespace extensions::firefox_schema_view {

namespace {

constexpr char kFirefoxOnly[] = "firefox_only";
constexpr char kChromium[] = "chromium";

AddOnCheck g_add_on_check = nullptr;
ContextOwner g_context_owner = nullptr;
ResultFilter g_result_filter = nullptr;

}  // namespace

bool HasMarks(const base::Value& node) {
  if (node.is_dict()) {
    return HasMarks(node.GetDict());
  }
  if (node.is_list()) {
    for (const base::Value& item : node.GetList()) {
      if (HasMarks(item)) {
        return true;
      }
    }
  }
  return false;
}

bool HasMarks(const base::DictValue& node) {
  if (node.contains(kFirefoxOnly) || node.contains(kChromium)) {
    return true;
  }
  for (const auto [key, value] : node) {
    if (HasMarks(value)) {
      return true;
    }
  }
  return false;
}

bool IsFirefoxOnly(const base::Value& node) {
  return node.is_dict() &&
         node.GetDict().FindBool(kFirefoxOnly).value_or(false);
}

base::Value ChromiumView(const base::Value& node) {
  if (node.is_dict()) {
    return base::Value(ChromiumView(node.GetDict()));
  }
  if (!node.is_list()) {
    return node.Clone();
  }
  base::ListValue list;
  for (const base::Value& item : node.GetList()) {
    if (!IsFirefoxOnly(item)) {
      list.Append(ChromiumView(item));
    }
  }
  return base::Value(std::move(list));
}

base::DictValue ChromiumView(const base::DictValue& node) {
  base::DictValue dict;
  for (const auto [key, value] : node) {
    if (key != kChromium && key != kFirefoxOnly && !IsFirefoxOnly(value)) {
      dict.Set(key, ChromiumView(value));
    }
  }
  if (const base::DictValue* chromium = node.FindDict(kChromium)) {
    for (const auto [key, value] : *chromium) {
      if (value.is_none()) {
        dict.Remove(key);
      } else {
        dict.Set(key, value.Clone());
      }
    }
  }
  return dict;
}

void SetAddOnCheck(AddOnCheck check, ContextOwner owner) {
  g_add_on_check = check;
  g_context_owner = owner;
}

std::string ResolvePattern(std::string text, const std::string& id) {
  if (text.starts_with("moz-extension://" + id + "/")) {
    text.replace(0, 3, "chrome");
  } else if (text.starts_with("moz-extension://*/")) {
    text.replace(0, std::string_view("moz-extension://*").size(),
                 "chrome-extension://" + id);
  }
  return text;
}

std::string ResolvePattern(std::string text, v8::Local<v8::Context> context) {
  if (!text.starts_with("moz-extension://") || !IsFirefoxContext(context)) {
    return text;
  }
  return ResolvePattern(std::move(text), g_context_owner(context));
}

void ResolveNavigationFilter(base::DictValue& filter, const std::string& id) {
  auto* urls = filter.FindList("url");
  if (!urls) {
    return;
  }
  const std::string origin = "moz-extension://" + id;
  // Conditions are alternatives. Keep the web schemes and their host
  // constraints together, and match the add-on only on its own origin.
  const size_t count = urls->size();
  for (size_t i = 0; i < count; ++i) {
    auto& item = (*urls)[i];
    if (!item.is_dict()) {
      continue;
    }
    auto& condition = item.GetDict();
    for (const char* field : {"urlPrefix", "urlEquals", "urlContains", "urlSuffix"}) {
      auto* value = condition.FindString(field);
      if (value && (*value == origin || value->starts_with(origin + "/"))) {
        value->replace(0, 3, "chrome");
      }
    }
    const auto* host = condition.FindString("hostEquals");
    if (host && *host != id) {
      continue;
    }
    const auto* schemes = condition.FindList("schemes");
    if (schemes && !std::ranges::any_of(*schemes, [](const auto& scheme) {
          return scheme == "moz-extension";
        })) {
      continue;
    }

    // Only a literal leading scheme denotes the address here. The same
    // text inside a path or a query must not change.
    base::DictValue own = condition.Clone();
    bool translated = false;
    for (const char* field : {"urlMatches", "originAndPathMatches"}) {
      auto* pattern = own.FindString(field);
      if (pattern && (pattern->starts_with("^moz-extension:") ||
                      pattern->starts_with("moz-extension:"))) {
        pattern->replace(pattern->front() == '^' ? 1 : 0, 3, "chrome");
        translated = true;
      }
    }
    if (schemes || translated) {
      own.Set("schemes", base::ListValue().Append("chrome-extension"));
      own.Set("hostEquals", id);
      urls->Append(std::move(own));
    }
  }
}

bool IsFirefoxContext(v8::Local<v8::Context> context) {
  return g_add_on_check && g_add_on_check(context);
}

void SetResultFilter(ResultFilter filter) {
  g_result_filter = filter;
}

void FilterResults(v8::Local<v8::Context> context,
                   std::string_view name,
                   bool is_event,
                   const v8::LocalVector<v8::Value>& values) {
  if (g_result_filter) {
    g_result_filter(context, name, is_event, values);
  }
  GiveFirefoxDocumentIds(context, name, values);
  if (is_event) {
    RestoreFirefoxStorageChanges(context, name, values);
  } else {
    GiveFirefoxScriptingResults(context, name, values);
  }
  OrderFirefoxPartitionKeys(context, name, values);
}

}  // namespace extensions::firefox_schema_view
