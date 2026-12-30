// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/firefox_members.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "base/strings/strcat.h"
#include "base/strings/string_split.h"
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

// The functions, events and constants of Chromium's namespaces that Firefox's
// schemas lack. Add-ons look for them to tell Chrome from Firefox, as in
// `const isFirefox = !chrome.downloads.onDeterminingFilename`, and then take
// Chrome's path, which may end in something this browser doesn't have, such as
// a Google account for identity.getAuthToken().
//
// Not here, though Firefox lacks them too: what works in this browser and shows
// or does something for the user that Firefox's path can't, which is
// declarativeNetRequest's count of blocked requests
// (setExtensionActionOptions(), getMatchedRules()) and its limits,
// tabs.createSplit() and tabs.unsplit(), and runtime.requestUpdateCheck().
constexpr auto kChromiumMembers = std::to_array<std::string_view>({
    "bookmarks.MAX_SUSTAINED_WRITE_OPERATIONS_PER_MINUTE",
    "bookmarks.MAX_WRITE_OPERATIONS_PER_HOUR",
    "bookmarks.ROOT_NODE_ID",
    "bookmarks.onChildrenReordered",
    "bookmarks.onImportBegan",
    "bookmarks.onImportEnded",
    "browsingData.removeAppcache",
    "browsingData.removeCacheStorage",
    "browsingData.removeFileSystems",
    "browsingData.removeIndexedDB",
    "browsingData.removeServiceWorkers",
    "browsingData.removeWebSQL",
    "cookies.getPartitionKey",
    "downloads.acceptDanger",
    "downloads.onDeterminingFilename",
    "downloads.setShelfEnabled",
    "downloads.setUiOptions",
    "extension.getExtensionTabs",
    "extension.onRequest",
    "extension.onRequestExternal",
    "extension.sendRequest",
    "extension.setUpdateUrlData",
    "identity.clearAllCachedAuthTokens",
    "identity.getAuthToken",
    "identity.getProfileUserInfo",
    "identity.onSignInChanged",
    "identity.removeCachedAuthToken",
    "management.createAppShortcut",
    "management.generateAppForLink",
    "management.getPermissionWarningsById",
    "management.getPermissionWarningsByManifest",
    "management.installReplacementWebApp",
    "management.launchApp",
    "management.setLaunchType",
    "management.uninstall",
    "notifications.getPermissionLevel",
    "notifications.onPermissionLevelChanged",
    "notifications.onShowSettings",
    "notifications.update",
    "omnibox.onActionExecuted",
    "omnibox.sendSuggestions",
    "permissions.addHostAccessRequest",
    "permissions.removeHostAccessRequest",
    "proxy.onProxyError",
    "runtime.getPackageDirectoryEntry",
    "runtime.markListenerRegistrationComplete",
    "runtime.onBrowserUpdateAvailable",
    "runtime.onConnectNative",
    "runtime.onEnabled",
    "runtime.onExtensionLoaded",
    "runtime.onRestartRequired",
    "runtime.restart",
    "runtime.restartAfterDelay",
    "sessions.getDevices",
    "tabs.MAX_CAPTURE_VISIBLE_TAB_CALLS_PER_SECOND",
    "tabs.TAB_INDEX_NONE",
    "tabs.getAllInWindow",
    "tabs.getSelected",
    "tabs.onActiveChanged",
    "tabs.onHighlightChanged",
    "tabs.onSelectionChanged",
    "tabs.sendRequest",
    "webRequest.onActionIgnored",
    "windows.onBoundsChanged",
});
static_assert(std::ranges::is_sorted(kChromiumMembers));

// The same, of the objects in a namespace, and of what Chromium's bindings add
// to one without a schema (runtime.dynamicId). storage's setAccessLevel() isn't
// here: add-ons that work in Firefox look for it (RoSeal), and it works.
constexpr std::string_view kChromiumProperties[] = {
    "privacy.services.alternateErrorPagesEnabled",
    "privacy.services.autofillAddressEnabled",
    "privacy.services.autofillCreditCardEnabled",
    "privacy.services.autofillEnabled",
    "privacy.services.autofillSettings",
    "privacy.services.searchSuggestEnabled",
    "privacy.services.spellingServiceEnabled",
    "privacy.services.translationServiceEnabled",
    "privacy.websites.adMeasurementEnabled",
    "privacy.websites.doNotTrackEnabled",
    "privacy.websites.fledgeEnabled",
    "privacy.websites.protectedContentEnabled",
    "privacy.websites.thirdPartyCookiesAllowed",
    "privacy.websites.topicsEnabled",
    "runtime.dynamicId",
};

// The same, of the global chrome: Chromium's functions for every page, and the
// namespaces that need no permission. Firefox has
// Element.openOrClosedShadowRoot in place of chrome.dom
// (firefox_shadow_root.h).
constexpr const char* kChromiumNamespaces[] = {"app", "csi", "dom",
                                               "loadTimes"};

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
  if (std::ranges::binary_search(kChromiumMembers, feature_name)) {
    return true;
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
  if (feature_name == "runtime.onUserScriptConnect" ||
      feature_name == "runtime.onUserScriptMessage") {
    return !permissions.HasAPIPermission(mojom::APIPermissionID::kUserScripts);
  }
  return feature_name == "downloads.open" &&
         !permissions.HasAPIPermission(mojom::APIPermissionID::kDownloadsOpen);
}

void DeleteChromiumProperties(ScriptContext& script_context,
                              std::string_view api_name,
                              v8::Local<v8::Object> api) {
  const Extension* extension = script_context.extension();
  if (!extension || !IsFirefoxAddOn(*extension)) {
    return;
  }
  v8::Isolate* isolate = script_context.isolate();
  v8::Local<v8::Context> context = script_context.v8_context();
  for (std::string_view path : kChromiumProperties) {
    if (!path.starts_with(api_name)) {
      continue;
    }
    const std::vector<std::string_view> keys = base::SplitStringPiece(
        path, ".", base::KEEP_WHITESPACE, base::SPLIT_WANT_ALL);
    if (keys[0] != api_name) {
      continue;
    }
    if (keys.size() == 2) {
      std::ignore = api->Delete(context, gin::StringToSymbol(isolate, keys[1]));
      continue;
    }
    v8::Local<v8::Value> parent;
    if (api->Get(context, gin::StringToSymbol(isolate, keys[1]))
            .ToLocal(&parent) &&
        parent->IsObject()) {
      std::ignore = parent.As<v8::Object>()->Delete(
          context, gin::StringToSymbol(isolate, keys[2]));
    }
  }
}

void DeleteChromiumNamespaces(ScriptContext& script_context,
                              v8::Local<v8::Object> object) {
  const Extension* extension = script_context.extension();
  if (!extension || !IsFirefoxAddOn(*extension)) {
    return;
  }
  for (const char* name : kChromiumNamespaces) {
    std::ignore =
        object->Delete(script_context.v8_context(),
                       gin::StringToSymbol(script_context.isolate(), name));
  }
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
      DeleteChromiumProperties(script_context, api_name, api.As<v8::Object>());
      DeleteUnavailable(script_context, context, api_name,
                        api.As<v8::Object>());
      v8::Local<v8::Object> browser_api =
          FindFirefoxBrowserApi(context, api.As<v8::Object>());
      if (!browser_api.IsEmpty()) {
        AddMissing(context, create_api(api_name), browser_api);
        DeleteChromiumProperties(script_context, api_name, browser_api);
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
