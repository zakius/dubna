// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/bindings/firefox_enums.h"

#include <tuple>

#include "base/containers/span.h"
#include "base/strings/string_util.h"
#include "extensions/renderer/bindings/firefox_schema_view.h"
#include "gin/converter.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"

namespace extensions {

namespace {

// The object at `name` in `parent`, which is made if it isn't there.
v8::Local<v8::Object> GetOrCreateObject(v8::Local<v8::Context> context,
                                        v8::Local<v8::Object> parent,
                                        std::string_view name) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Local<v8::String> key = gin::StringToSymbol(isolate, name);
  v8::Local<v8::Value> value;
  if (parent->Get(context, key).ToLocal(&value) && value->IsObject()) {
    return value.As<v8::Object>();
  }
  v8::Local<v8::Object> object = v8::Object::New(isolate);
  std::ignore = parent->CreateDataProperty(context, key, object);
  return object;
}

// Adds `values` under Firefox's keys to the enum type `type` in `parent`.
void AddEnum(v8::Local<v8::Context> context,
             v8::Local<v8::Object> parent,
             std::string_view type,
             base::span<const std::string_view> values) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Local<v8::Object> object = GetOrCreateObject(context, parent, type);
  for (std::string_view value : values) {
    std::ignore = object->CreateDataProperty(
        context, gin::StringToSymbol(isolate, base::ToUpperASCII(value)),
        gin::StringToSymbol(isolate, value));
  }
}

}  // namespace

void AddFirefoxEnums(
    v8::Local<v8::Context> context,
    std::string_view api_name,
    const std::map<std::string,
                   std::vector<std::pair<std::string, std::string>>>& enums,
    v8::Local<v8::Object> object) {
  if (!firefox_schema_view::IsFirefoxContext(context)) {
    return;
  }

  for (const auto& [type, entries] : enums) {
    std::vector<std::string_view> values;
    for (const auto& [value, key] : entries) {
      if (key != base::ToUpperASCII(value)) {
        values.push_back(value);
      }
    }
    if (!values.empty()) {
      AddEnum(context, object, type, values);
    }
  }

  // What Firefox's schemas have and this browser's lack.
  // declarativeNetRequest.ResourceType isn't here: rules can't name Firefox's
  // other types in this browser, and add-ons pass all of the object's values as
  // a rule's resourceTypes.
  if (api_name == "bookmarks") {
    AddEnum(context, object, "BookmarkTreeNodeType",
            {"bookmark", "folder", "separator"});
  } else if (api_name == "browserSettings") {
    AddEnum(context, object, "ImageAnimationBehavior",
            {"normal", "none", "once"});
    AddEnum(context, object, "ContextMenuMouseEvent", {"mouseup", "mousedown"});
    AddEnum(context, object, "ColorManagementMode",
            {"off", "full", "tagged_only"});
  } else if (api_name == "privacy") {
    // Firefox has privacy.network and privacy.websites as namespaces of their
    // own.
    v8::Local<v8::Object> network =
        GetOrCreateObject(context, object, "network");
    AddEnum(context, network, "IPHandlingPolicy",
            {"default", "default_public_and_private_interfaces",
             "default_public_interface_only", "disable_non_proxied_udp",
             "proxy_only"});
    AddEnum(context, network, "HTTPSOnlyModeOption",
            {"always", "private_browsing", "never"});
    AddEnum(context, GetOrCreateObject(context, object, "websites"),
            "TrackingProtectionModeOption",
            {"always", "never", "private_browsing"});
  } else if (api_name == "runtime") {
    AddEnum(context, object, "PlatformArch",
            {"ppc64", "s390x", "sparc64", "noarch"});
    AddEnum(context, object, "OnInstalledReason", {"browser_update"});
  } else if (api_name == "tabs") {
    AddEnum(context, object, "UpdatePropertyName", kFirefoxTabProperties);
  } else if (api_name == "types") {
    AddEnum(context, object, "SettingScope",
            {"regular", "regular_only", "incognito_persistent",
             "incognito_session_only"});
  } else if (api_name == "webRequest") {
    AddEnum(context, object, "ResourceType", kFirefoxResourceTypes);
    AddEnum(context, object, "CertificateTransparencyStatus",
            {"not_applicable", "policy_compliant", "policy_not_enough_scts",
             "policy_not_diverse_scts"});
    AddEnum(context, object, "TransportWeaknessReasons", {"cipher"});
  } else if (api_name == "windows") {
    AddEnum(context, object, "WindowState", {"docked"});
    AddEnum(context, object, "CreateType", {"detached_panel"});
  }
}

}  // namespace extensions
