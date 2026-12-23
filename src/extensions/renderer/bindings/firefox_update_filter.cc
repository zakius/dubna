// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/bindings/firefox_update_filter.h"

#include <algorithm>
#include <utility>

#include "base/containers/span.h"
#include "base/memory/raw_ptr.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "extensions/renderer/bindings/firefox_schema_view.h"
#include "gin/arguments.h"
#include "gin/converter.h"
#include "url/gurl.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"

namespace extensions {

namespace {

// Firefox's UpdatePropertyName (browser/components/extensions/schemas/
// tabs.json).
constexpr std::string_view kPropertyNames[] = {
    "attention",    "audible",     "autoDiscardable", "discarded", "favIconUrl",
    "groupId",      "hidden",      "isArticle",       "mutedInfo", "pinned",
    "sharingState", "splitViewId", "status",          "title",     "url"};

constexpr char kProxyOnRequest[] = "proxy.onRequest";

// Firefox's webRequest.ResourceType (toolkit/components/extensions/schemas/
// web_request.json).
constexpr std::string_view kResourceTypes[] = {
    "main_frame", "sub_frame",      "stylesheet",  "script",    "image",
    "object",     "xmlhttprequest", "xslt",        "ping",      "beacon",
    "xml_dtd",    "font",           "media",       "websocket", "csp_report",
    "imageset",   "web_manifest",   "speculative", "json",      "other"};

// windows.WINDOW_ID_CURRENT (extension_misc::kCurrentWindowId, which the
// bindings' DEPS keep out).
constexpr int kCurrentWindowId = -2;

// Firefox's UpdateFilter keys, and its RequestFilter's.
constexpr std::string_view kFilterKeys[] = {"urls", "properties", "tabId",
                                            "windowId", "cookieStoreId"};
constexpr std::string_view kRequestFilterKeys[] = {"urls", "types", "tabId",
                                                   "windowId", "incognito"};

// Reads a filter object as Firefox's schema does, with Firefox's messages.
// A getter of the object can throw: then the exception is pending, and the
// read stops with no message.
class FilterReader {
 public:
  FilterReader(v8::Local<v8::Context> context,
               v8::Local<v8::Object> object,
               std::string_view event_name,
               std::string* error)
      : context_(context),
        object_(object),
        event_name_(event_name),
        error_(error) {}

  bool failed() const { return failed_; }

  // Refuses the keys Firefox's schema doesn't have.
  void CheckKeys() {
    v8::Local<v8::Array> names;
    std::vector<std::string> keys;
    if (!object_->GetOwnPropertyNames(context_).ToLocal(&names)) {
      failed_ = true;
      return;
    }
    gin::ConvertFromV8(v8::Isolate::GetCurrent(), names, &keys);
    base::span<const std::string_view> known = kFilterKeys;
    if (event_name_ == kProxyOnRequest) {
      known = kRequestFilterKeys;
    }
    for (const std::string& key : keys) {
      if (std::ranges::find(known, key) == known.end()) {
        Fail(base::StrCat({"Unexpected property \"", key, "\""}));
        return;
      }
    }
  }

  // `object[key]`, or an empty handle when it is missing, null or undefined.
  v8::Local<v8::Value> Get(std::string_view key) {
    v8::Local<v8::Value> value;
    if (failed_) {
      return value;
    }
    if (!object_
             ->Get(context_,
                   gin::StringToSymbol(v8::Isolate::GetCurrent(), key))
             .ToLocal(&value)) {
      failed_ = true;
      return v8::Local<v8::Value>();
    }
    return value->IsNullOrUndefined() ? v8::Local<v8::Value>() : value;
  }

  // `object[key]` as a non-empty array of strings.
  std::optional<std::vector<std::string>> Strings(std::string_view key) {
    v8::Local<v8::Value> value = Get(key);
    if (value.IsEmpty()) {
      return std::nullopt;
    }
    if (!value->IsArray()) {
      Fail(base::StrCat({"Error processing ", key, ": Expected array"}));
      return std::nullopt;
    }
    v8::Local<v8::Array> array = value.As<v8::Array>();
    if (array->Length() == 0) {
      Fail(base::StrCat({"Error processing ", key,
                         ": Array requires at least 1 items; you have 0"}));
      return std::nullopt;
    }
    std::vector<std::string> strings;
    for (uint32_t i = 0; i < array->Length(); ++i) {
      v8::Local<v8::Value> item;
      if (!array->Get(context_, i).ToLocal(&item)) {
        failed_ = true;
        return std::nullopt;
      }
      std::string text;
      if (!item->IsString() ||
          !gin::ConvertFromV8(v8::Isolate::GetCurrent(), item, &text)) {
        Fail(base::StrCat({"Error processing ", key, ".",
                           base::NumberToString(i), ": Expected string"}));
        return std::nullopt;
      }
      strings.push_back(std::move(text));
    }
    return strings;
  }

  // The same, each one of `known`, an enumeration of Firefox's schema.
  std::optional<std::vector<std::string>> Names(
      std::string_view key,
      base::span<const std::string_view> known) {
    std::optional<std::vector<std::string>> names = Strings(key);
    for (size_t i = 0; names && i < names->size(); ++i) {
      if (std::ranges::find(known, (*names)[i]) == known.end()) {
        Fail(base::StrCat(
            {"Error processing ", key, ".", base::NumberToString(i),
             ": Invalid enumeration value \"", (*names)[i], "\""}));
      }
    }
    return names;
  }

  std::optional<int> Integer(std::string_view key) {
    v8::Local<v8::Value> value = Get(key);
    if (value.IsEmpty()) {
      return std::nullopt;
    }
    if (!value->IsInt32()) {
      Fail(base::StrCat({"Error processing ", key, ": Expected integer"}));
      return std::nullopt;
    }
    return value.As<v8::Int32>()->Value();
  }

  std::optional<bool> Boolean(std::string_view key) {
    v8::Local<v8::Value> value = Get(key);
    if (value.IsEmpty()) {
      return std::nullopt;
    }
    if (!value->IsBoolean()) {
      Fail(base::StrCat({"Error processing ", key, ": Expected boolean"}));
      return std::nullopt;
    }
    return value.As<v8::Boolean>()->Value();
  }

  std::optional<std::string> String(std::string_view key) {
    v8::Local<v8::Value> value = Get(key);
    std::string text;
    if (value.IsEmpty()) {
      return std::nullopt;
    }
    if (!value->IsString() ||
        !gin::ConvertFromV8(v8::Isolate::GetCurrent(), value, &text)) {
      Fail(base::StrCat({"Error processing ", key, ": Expected string"}));
      return std::nullopt;
    }
    return text;
  }

  void Fail(std::string_view detail) {
    if (!failed_) {
      *error_ = base::StrCat({"Type error for parameter filter (", detail,
                              ") for ", event_name_, "."});
      failed_ = true;
    }
  }

 private:
  v8::Local<v8::Context> context_;
  v8::Local<v8::Object> object_;
  std::string_view event_name_;
  raw_ptr<std::string> error_;
  bool failed_ = false;
};

// An update as the filters see it: what they read of tabs.onUpdated's
// arguments (tabId, changeInfo, tab), taken once from the objects' own data
// properties, so that no add-on script runs while the filters are checked.
struct Update {
  std::optional<int> tab_id;
  std::optional<int> window_id;
  std::optional<std::string> cookie_store_id;
  GURL url;
  // tabs.onUpdated's changeInfo, and the names of its properties.
  v8::Local<v8::Object> changes;
  std::vector<std::string> changed;
  // The window of windows.WINDOW_ID_CURRENT.
  std::optional<int> current_window_id;
  // proxy.onRequest's.
  std::optional<std::string> type;
  std::optional<bool> incognito;
};

// `object`'s own property `key`, or an empty handle.
v8::Local<v8::Value> Own(v8::Local<v8::Context> context,
                         v8::Local<v8::Object> object,
                         std::string_view key) {
  v8::Local<v8::String> name =
      gin::StringToSymbol(v8::Isolate::GetCurrent(), key);
  v8::Local<v8::Value> value;
  if (!object->HasOwnProperty(context, name).FromMaybe(false) ||
      !object->Get(context, name).ToLocal(&value)) {
    return v8::Local<v8::Value>();
  }
  return value;
}

std::optional<int> OwnInteger(v8::Local<v8::Context> context,
                              v8::Local<v8::Object> object,
                              std::string_view key) {
  v8::Local<v8::Value> value = Own(context, object, key);
  if (value.IsEmpty() || !value->IsInt32()) {
    return std::nullopt;
  }
  return value.As<v8::Int32>()->Value();
}

std::optional<std::string> OwnString(v8::Local<v8::Context> context,
                                     v8::Local<v8::Object> object,
                                     std::string_view key) {
  v8::Local<v8::Value> value = Own(context, object, key);
  std::string text;
  if (value.IsEmpty() || !value->IsString() ||
      !gin::ConvertFromV8(v8::Isolate::GetCurrent(), value, &text)) {
    return std::nullopt;
  }
  return text;
}

// proxy.onRequest's details, read as an update is.
Update ReadRequest(v8::Local<v8::Context> context,
                   v8::Local<v8::Object> details,
                   std::optional<int> window_id) {
  Update request;
  request.tab_id = OwnInteger(context, details, "tabId");
  request.window_id = window_id;
  request.type = OwnString(context, details, "type");
  request.url =
      GURL(OwnString(context, details, "url").value_or(std::string()));
  v8::Local<v8::Value> incognito = Own(context, details, "incognito");
  if (!incognito.IsEmpty() && incognito->IsBoolean()) {
    request.incognito = incognito.As<v8::Boolean>()->Value();
  }
  return request;
}

// nullopt for arguments of another shape, for which every listener runs.
std::optional<Update> ReadUpdate(v8::Local<v8::Context> context,
                                 const v8::LocalVector<v8::Value>& args,
                                 std::optional<int> request_window_id) {
  if (args.size() == 1 && args[0]->IsObject()) {
    return ReadRequest(context, args[0].As<v8::Object>(), request_window_id);
  }
  if (args.size() < 3 || !args[1]->IsObject() || !args[2]->IsObject()) {
    return std::nullopt;
  }
  v8::Local<v8::Object> changes = args[1].As<v8::Object>();
  v8::Local<v8::Object> tab = args[2].As<v8::Object>();
  Update update;
  if (args[0]->IsInt32()) {
    update.tab_id = args[0].As<v8::Int32>()->Value();
  }
  update.window_id = OwnInteger(context, tab, "windowId");
  update.cookie_store_id = OwnString(context, tab, "cookieStoreId");
  // A tab whose URL the add-on may not see has none, and matches no URL.
  update.url = GURL(OwnString(context, tab, "url").value_or(std::string()));
  update.changes = changes;
  v8::Local<v8::Array> names;
  if (changes->GetOwnPropertyNames(context).ToLocal(&names)) {
    gin::ConvertFromV8(v8::Isolate::GetCurrent(), names, &update.changed);
  }
  return update;
}

// In Firefox a pattern's scheme * also covers ws: and wss:, which in
// Chromium it doesn't.
bool PatternMatches(const URLPattern& pattern, const GURL& url) {
  if (pattern.MatchesURL(url)) {
    return true;
  }
  if (!url.SchemeIsWSOrWSS() || pattern.scheme() != "*") {
    return false;
  }
  GURL::Replacements replacements;
  replacements.SetSchemeStr(url.SchemeIs("wss") ? "https" : "http");
  return pattern.MatchesURL(url.ReplaceComponents(replacements));
}

bool Matches(const FirefoxUpdateFilters::Filter& filter, const Update& update) {
  if ((filter.tab_id && update.tab_id != filter.tab_id) ||
      (filter.cookie_store_id &&
       update.cookie_store_id != filter.cookie_store_id) ||
      (filter.incognito && update.incognito != filter.incognito)) {
    return false;
  }
  if (filter.types &&
      (!update.type ||
       std::ranges::find(*filter.types, *update.type) == filter.types->end())) {
    return false;
  }
  // As in Firefox, WINDOW_ID_CURRENT names a window at each update, not when
  // the listener was added. For a request it names none, as in Firefox.
  if (filter.window_id) {
    std::optional<int> window_id = filter.window_id;
    if (*window_id == kCurrentWindowId) {
      window_id = update.current_window_id;
    }
    if (!window_id || update.window_id != window_id) {
      return false;
    }
  }
  // As in Firefox, a listener for some properties runs when one of them
  // changed. Firefox's names that Chromium's changes don't have (`hidden`,
  // `isArticle`, `attention`, `sharingState`) never match.
  if (filter.properties &&
      std::ranges::none_of(*filter.properties, [&](const std::string& name) {
        return std::ranges::find(update.changed, name) != update.changed.end();
      })) {
    return false;
  }
  if (filter.urls &&
      (!update.url.is_valid() ||
       std::ranges::none_of(*filter.urls, [&](const URLPattern& pattern) {
         return PatternMatches(pattern, update.url);
       }))) {
    return false;
  }
  return true;
}

// The update's changes with only the properties a `properties` filter names,
// as Firefox gives them: for a load, `status` only to a filter with `status`,
// and `url` only to one with `url`. Chromium's changes and Firefox's filter
// use the same names.
v8::Local<v8::Object> OnlyProperties(
    v8::Local<v8::Context> context,
    const Update& update,
    const std::vector<std::string>& properties) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Local<v8::Object> changes = v8::Object::New(isolate);
  for (const std::string& name : update.changed) {
    if (std::ranges::find(properties, name) == properties.end()) {
      continue;
    }
    v8::Local<v8::Value> value = Own(context, update.changes, name);
    if (value.IsEmpty()) {
      continue;
    }
    changes
        ->CreateDataProperty(context, gin::StringToSymbol(isolate, name), value)
        .Check();
  }
  return changes;
}

}  // namespace

FirefoxUpdateFilters::Filter::Filter() = default;
FirefoxUpdateFilters::Filter::Filter(Filter&&) = default;
FirefoxUpdateFilters::Filter& FirefoxUpdateFilters::Filter::operator=(
    Filter&&) = default;
FirefoxUpdateFilters::Filter::~Filter() = default;

FirefoxUpdateFilters::FirefoxUpdateFilters() = default;
FirefoxUpdateFilters::~FirefoxUpdateFilters() = default;

// static
bool FirefoxUpdateFilters::IsNextEmpty(const gin::Arguments& arguments) {
  v8::Local<v8::Value> next = arguments.PeekNext();
  return !next.IsEmpty() && next->IsNullOrUndefined() &&
         firefox_schema_view::IsFirefoxContext(
             arguments.GetHolderCreationContext());
}

bool FirefoxUpdateFilters::Takes(std::string_view event_name,
                                 v8::Local<v8::Context> context) {
  return (event_name == "tabs.onUpdated" || event_name == kProxyOnRequest) &&
         firefox_schema_view::IsFirefoxContext(context);
}

// static
std::optional<FirefoxUpdateFilters::Filter> FirefoxUpdateFilters::Read(
    v8::Local<v8::Context> context,
    v8::Local<v8::Value> value,
    std::string_view event_name,
    std::string* error) {
  if (!value->IsObject() || value->IsArray() || value->IsFunction()) {
    *error = base::StrCat({"Incorrect argument types for ", event_name, "."});
    return std::nullopt;
  }
  FilterReader reader(context, value.As<v8::Object>(), event_name, error);
  reader.CheckKeys();
  Filter filter;
  if (std::optional<std::vector<std::string>> patterns =
          reader.Strings("urls")) {
    filter.urls.emplace();
    for (const std::string& text : *patterns) {
      // Firefox builds the patterns after addListener() has returned, so one
      // that doesn't parse throws nothing there: it matches no URL. So do
      // Firefox's own schemes here, such as moz-extension:.
      URLPattern pattern(URLPattern::SCHEME_ALL);
      if (pattern.Parse(text) == URLPattern::ParseResult::kSuccess) {
        filter.urls->push_back(std::move(pattern));
      }
    }
  }
  if (event_name == kProxyOnRequest) {
    // proxy.onRequest's RequestFilter needs its URLs.
    if (!filter.urls) {
      reader.Fail("Property \"urls\" is required");
    }
    filter.types = reader.Names("types", kResourceTypes);
    filter.tab_id = reader.Integer("tabId");
    filter.window_id = reader.Integer("windowId");
    filter.incognito = reader.Boolean("incognito");
  } else {
    filter.properties = reader.Names("properties", kPropertyNames);
    filter.tab_id = reader.Integer("tabId");
    filter.window_id = reader.Integer("windowId");
    filter.cookie_store_id = reader.String("cookieStoreId");
  }
  if (reader.failed()) {
    return std::nullopt;
  }
  return filter;
}

void FirefoxUpdateFilters::Add(v8::Isolate* isolate,
                               v8::Local<v8::Function> listener,
                               Filter filter) {
  entries_.push_back(
      {v8::Global<v8::Function>(isolate, listener), std::move(filter)});
}

void FirefoxUpdateFilters::Remove(v8::Local<v8::Function> listener) {
  std::erase_if(entries_, [&listener](const Entry& entry) {
    return entry.listener == listener;
  });
}

void FirefoxUpdateFilters::Clear() {
  entries_.clear();
}

std::vector<std::optional<v8::LocalVector<v8::Value>>>
FirefoxUpdateFilters::Arguments(const v8::LocalVector<v8::Function>& listeners,
                                v8::Local<v8::Context> context,
                                const v8::LocalVector<v8::Value>& args,
                                std::optional<int> current_window_id,
                                std::optional<int> request_window_id) const {
  std::vector<std::optional<v8::LocalVector<v8::Value>>> listener_args(
      listeners.size(), args);
  if (entries_.empty()) {
    return listener_args;
  }
  std::optional<Update> update = ReadUpdate(context, args, request_window_id);
  if (!update) {
    return listener_args;
  }
  update->current_window_id = current_window_id;
  for (size_t i = 0; i < listeners.size(); ++i) {
    for (const Entry& entry : entries_) {
      if (entry.listener != listeners[i]) {
        continue;
      }
      if (!Matches(entry.filter, *update)) {
        listener_args[i].reset();
      } else if (entry.filter.properties) {
        (*listener_args[i])[1] =
            OnlyProperties(context, *update, *entry.filter.properties);
      }
    }
  }
  return listener_args;
}

}  // namespace extensions
