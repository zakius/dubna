// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/common/firefox_optional_permission.h"

#include <algorithm>

#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "base/values.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/manifest.h"
#include "extensions/common/manifest_constants.h"

namespace extensions {

namespace {

// The permissions of Firefox's schemas (toolkit/components/extensions/schemas/
// and browser/components/extensions/schemas/) that this browser has.
// "contextMenus" stands for "menus" too, which is its alias here.
constexpr std::string_view kFirefoxPermissions[] = {
    "activeTab",
    "alarms",
    "bookmarks",
    "browserSettings",
    "browsingData",
    "captivePortal",
    "clipboardRead",
    "clipboardWrite",
    "contextMenus",
    "contextualIdentities",
    "cookies",
    "declarativeNetRequest",
    "declarativeNetRequestFeedback",
    "declarativeNetRequestWithHostAccess",
    "devtools",
    "dns",
    "downloads",
    "downloads.open",
    "find",
    "geolocation",
    "history",
    "identity",
    "idle",
    "management",
    "menus.overrideContext",
    "nativeMessaging",
    "notifications",
    "privacy",
    "proxy",
    "publicSuffix",
    "scripting",
    "search",
    "sessions",
    "storage",
    "tabGroups",
    "tabHide",
    "tabs",
    "theme",
    "topSites",
    "unlimitedStorage",
    "userScripts",
    "webNavigation",
    "webRequest",
    "webRequestAuthProvider",
    "webRequestBlocking",
    "webRequestFilterResponse",
    "webRequestFilterResponse.serviceWorkerScript",
};

// PRIVILEGED_PERMS in Firefox's Extension.sys.mjs.
constexpr std::string_view kPrivilegedPermissions[] = {
    "activityLog",
    "mozillaAddons",
    "networkStatus",
    "telemetry",
};

constexpr std::string_view kDevTools = "devtools";

bool ListsDevTools(const Extension& extension, std::string_view key) {
  const base::ListValue* names = extension.manifest()->value()->FindList(key);
  return names && names->contains(kDevTools);
}

}  // namespace

bool IsOptionalForFirefoxAddOn(const Extension& extension,
                               mojom::APIPermissionID permission) {
  return (permission == mojom::APIPermissionID::kDevtools ||
          permission == mojom::APIPermissionID::kProxy) &&
         IsFirefoxAddOn(extension);
}

bool TakeOptionalDevTools(const Extension& extension,
                          std::string_view key,
                          std::vector<std::string>* names) {
  return IsFirefoxAddOn(extension) && std::erase(*names, kDevTools) > 0 &&
         key == manifest_keys::kOptionalPermissions;
}

bool AsksForDevToolsLater(const Extension& extension) {
  return IsFirefoxAddOn(extension) &&
         ListsDevTools(extension, manifest_keys::kOptionalPermissions) &&
         !ListsDevTools(extension, manifest_keys::kPermissions);
}

bool IsOptionalOnlyForFirefoxAddOn(const Extension& extension,
                                   std::string_view key,
                                   mojom::APIPermissionID permission) {
  return permission == mojom::APIPermissionID::kUserScripts &&
         key == manifest_keys::kPermissions &&
         extension.manifest_version() >= 3 && IsFirefoxAddOn(extension);
}

bool IsAvailableToFirefoxAddOn(const Extension& extension,
                               mojom::APIPermissionID permission) {
  return permission == mojom::APIPermissionID::kWebRequestBlocking &&
         IsFirefoxAddOn(extension);
}

bool IsUnknownPermissionForFirefoxAddOn(const Extension& extension,
                                        std::string_view name) {
  return IsFirefoxAddOn(extension) &&
         !std::ranges::contains(kFirefoxPermissions, name);
}

bool HasFirefoxPrivilegedPermission(const Extension& extension,
                                    std::u16string* error) {
  if (!IsFirefoxAddOn(extension) ||
      !Manifest::IsUnpackedLocation(extension.location())) {
    return false;
  }
  const base::ListValue* names =
      extension.manifest()->value()->FindList(manifest_keys::kPermissions);
  if (!names) {
    return false;
  }
  for (const base::Value& name : *names) {
    if (name.is_string() &&
        std::ranges::contains(kPrivilegedPermissions, name.GetString())) {
      *error = base::UTF8ToUTF16(base::StrCat(
          {"Using the privileged permission '", name.GetString(),
           "' requires a privileged add-on. See https://mzl.la/3NS9KJd for "
           "more details about how to develop a privileged add-on."}));
      return true;
    }
  }
  return false;
}

}  // namespace extensions
