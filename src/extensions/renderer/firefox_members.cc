// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/firefox_members.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "base/strings/strcat.h"
#include "extensions/common/extension.h"
#include "extensions/common/extension_api.h"
#include "extensions/common/features/feature.h"
#include "extensions/common/features/feature_provider.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/mojom/api_permission_id.mojom-shared.h"
#include "extensions/common/mojom/context_type.mojom.h"
#include "extensions/common/permissions/permission_set.h"
#include "extensions/common/permissions/permissions_data.h"
#include "extensions/common/permissions/permissions_info.h"
#include "extensions/common/url_pattern.h"
#include "extensions/renderer/firefox_browser_object.h"
#include "extensions/renderer/firefox_user_scripts.h"
#include "extensions/renderer/script_context.h"
#include "gin/converter.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-value.h"

namespace extensions {

namespace {

// Copies to `object` the properties of `source` that it lacks.
void AddMissing(v8::Local<v8::Context> context,
                v8::Local<v8::Object> source,
                v8::Local<v8::Object> object) {
  v8::Local<v8::Array> names;
  if (!source->GetOwnPropertyNames(context).ToLocal(&names)) {
    return;
  }
  for (uint32_t i = 0; i < names->Length(); ++i) {
    v8::Local<v8::Value> name;
    v8::Local<v8::Value> member;
    if (names->Get(context, i).ToLocal(&name) && name->IsName() &&
        !object->HasOwnProperty(context, name.As<v8::Name>()).FromMaybe(true) &&
        source->Get(context, name).ToLocal(&member)) {
      std::ignore =
          object->CreateDataProperty(context, name.As<v8::Name>(), member);
    }
  }
}

bool HasAllUrls(const PermissionsData& permissions) {
  return std::ranges::any_of(permissions.active_permissions().explicit_hosts(),
                             &URLPattern::match_all_urls);
}

// Deletes from `object`, the namespace `api_name`, the functions and objects,
// such as dns.dohSettings, that the context's add-on lost the permission for:
// management keeps getSelf(), which needs none. A namespace that went as a
// whole (DeleteLostFirefoxApis()) keeps them for a page that still holds it, as
// in Chromium, and they throw when called.
void DeleteUnavailable(ScriptContext& script_context,
                       v8::Local<v8::Context> context,
                       const std::string& api_name,
                       v8::Local<v8::Object> object) {
  const Feature* api = FeatureProvider::GetAPIFeature(api_name);
  v8::Local<v8::Array> names;
  if (!api ||
      !script_context.IsAnyFeatureAvailableToContext(
          *api, CheckAliasStatus::NOT_ALLOWED) ||
      !object->GetOwnPropertyNames(context).ToLocal(&names)) {
    return;
  }
  for (uint32_t i = 0; i < names->Length(); ++i) {
    v8::Local<v8::Value> name;
    v8::Local<v8::Value> member;
    if (!names->Get(context, i).ToLocal(&name) || !name->IsString() ||
        !object->Get(context, name).ToLocal(&member) || !member->IsObject()) {
      continue;
    }
    std::string feature = base::StrCat(
        {api_name, ".", gin::V8ToString(script_context.isolate(), name)});
    if (!script_context.GetAvailability(feature).is_available() ||
        IsHiddenFromFirefoxAddOn(script_context, feature)) {
      std::ignore = object->Delete(context, name);
    }
  }
}

}  // namespace

bool IsHiddenFromFirefoxAddOn(const ScriptContext& script_context,
                              std::string_view feature_name) {
  const Extension* extension = script_context.extension();
  if (!extension || !IsFirefoxAddOn(*extension)) {
    return false;
  }
  if (feature_name == "storage.session") {
    return script_context.context_type() == mojom::ContextType::kContentScript;
  }
  const PermissionsData& permissions = *extension->permissions_data();
  if (feature_name == "tabs.captureTab") {
    return !HasAllUrls(permissions);
  }
  if (feature_name == "tabs.captureVisibleTab") {
    return !HasAllUrls(permissions) &&
           !permissions.HasAPIPermission(mojom::APIPermissionID::kActiveTab);
  }
  return feature_name == "downloads.open" &&
         !permissions.HasAPIPermission(mojom::APIPermissionID::kDownloadsOpen);
}

void UpdateFirefoxMembers(
    ScriptContext& script_context,
    v8::Local<v8::Object> apis,
    base::FunctionRef<v8::Local<v8::Object>(const std::string&)> create_api) {
  const Extension* extension = script_context.extension();
  if (!extension || !IsFirefoxAddOn(*extension)) {
    return;
  }

  v8::Isolate* isolate = script_context.isolate();
  v8::Local<v8::Context> context = script_context.v8_context();
  v8::Context::Scope context_scope(context);
  v8::TryCatch try_catch(isolate);
  v8::Local<v8::Array> names;
  if (!apis->GetOwnPropertyNames(context).ToLocal(&names)) {
    return;
  }
  for (uint32_t i = 0; i < names->Length(); ++i) {
    v8::Local<v8::Value> name;
    v8::Local<v8::Value> api;
    if (!names->Get(context, i).ToLocal(&name) ||
        !apis->Get(context, name).ToLocal(&api) || !api->IsObject()) {
      continue;
    }
    // A namespace without a schema of its own only holds others.
    std::string api_name = gin::V8ToString(isolate, name);
    if (ExtensionAPI::GetSharedInstance()->GetSchema(api_name)) {
      AddMissing(context, create_api(api_name), api.As<v8::Object>());
      DeleteUnavailable(script_context, context, api_name,
                        api.As<v8::Object>());
      v8::Local<v8::Object> browser_api =
          FindFirefoxBrowserApi(context, api.As<v8::Object>());
      if (!browser_api.IsEmpty()) {
        AddMissing(context, create_api(api_name), browser_api);
        DeleteUnavailable(script_context, context, api_name, browser_api);
      }
    }
  }
}

void DeleteLostFirefoxApis(ScriptContext& script_context,
                           const std::vector<std::string>& available,
                           v8::Local<v8::Object> object) {
  const Extension* extension = script_context.extension();
  // Content scripts have namespaces that this code adds itself, not by a
  // feature (AddFirefoxContentScriptApi()).
  if (!extension || !IsFirefoxAddOn(*extension) ||
      script_context.context_type() == mojom::ContextType::kContentScript) {
    return;
  }
  v8::Isolate* isolate = script_context.isolate();
  v8::Local<v8::Context> context = script_context.v8_context();
  v8::TryCatch try_catch(isolate);
  v8::Local<v8::Array> names;
  if (!object->GetOwnPropertyNames(context).ToLocal(&names)) {
    return;
  }
  for (uint32_t i = 0; i < names->Length(); ++i) {
    v8::Local<v8::Value> name;
    if (!names->Get(context, i).ToLocal(&name) || !name->IsString()) {
      continue;
    }
    std::string api_name = gin::V8ToString(isolate, name);
    // The add-on's own properties, and the APIs that need no permission, stay.
    if (!FeatureProvider::GetAPIFeature(api_name) ||
        !PermissionsInfo::GetInstance()->GetByName(api_name)) {
      continue;
    }
    if (std::ranges::none_of(available, [&](std::string_view feature) {
          return FirefoxApiProperty(feature.substr(0, feature.find('.'))) ==
                 api_name;
        })) {
      std::ignore = object->Delete(context, name);
    }
  }
}

}  // namespace extensions
