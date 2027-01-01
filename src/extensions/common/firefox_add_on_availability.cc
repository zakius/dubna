// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/common/firefox_add_on_availability.h"

#include <array>
#include <string_view>

#include "extensions/common/context_data.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/manifest.h"
#include "extensions/common/manifest_handlers/permissions_parser.h"
#include "extensions/common/mojom/api_permission_id.mojom-shared.h"
#include "extensions/common/mojom/context_type.mojom.h"
#include "extensions/common/permissions/permission_set.h"
#include "extensions/common/permissions/permissions_data.h"
#include "url/gurl.h"

namespace extensions::firefox_add_on_availability {

namespace {

// dubna's tools/firefox_gates.py checks that this list and the features with
// the flag are the same.
constexpr auto kFeatures = std::to_array<std::string_view>({
    "browserSettings",
    "captivePortal",
    "clipboard.onClipboardDataChanged",
    "contentScripts",
    "contextMenus.overrideContext",
    "contextualIdentities",
    "declarativeNetRequest.testMatchOutcome",
    "dns.dohSettings",
    "find",
    "management.install",
    "menus",
    "menus.overrideContext",
    "notifications.onShown",
    "pageAction",
    "runtime.connectNative",
    "runtime.getContexts",
    "runtime.getDocumentId",
    "runtime.getFrameId",
    "runtime.sendNativeMessage",
    "scripting",
    "search.get",
    "search.search",
    "sessions.forgetClosedTab",
    "sessions.forgetClosedWindow",
    "sessions.getTabValue",
    "sessions.getWindowValue",
    "sessions.removeTabValue",
    "sessions.removeWindowValue",
    "sessions.setTabValue",
    "sessions.setWindowValue",
    "sidebarAction",
    "storage.session",
    "tabGroups",
    "tabs.moveInSuccession",
    "tabs.hide",
    "tabs.show",
    "theme",
    "webRequest.filterResponseData",
    "theme.reset",
    "theme.update",
    "userScriptsLegacy",
});

// Whether `extension` has declarativeNetRequest.testMatchOutcome(). Chromium
// gives it to unpacked extensions. A Firefox add-on has it with the
// declarativeNetRequestFeedback permission, however it was installed. One that
// may still ask for the permission has the function from the start, since a
// context's API object doesn't change; it fails without the permission
// (FirefoxTestPermissionError()).
bool HasTestMatchOutcome(const Extension& extension) {
  if (!IsFirefoxAddOn(extension)) {
    return Manifest::IsUnpackedLocation(extension.location());
  }
  constexpr auto kFeedback =
      mojom::APIPermissionID::kDeclarativeNetRequestFeedback;
  return extension.permissions_data()->HasAPIPermission(kFeedback) ||
         PermissionsParser::GetOptionalPermissions(&extension)
             .HasAPIPermission(kFeedback);
}

bool IsAvailable(std::string_view api_full_name,
                 const Extension* extension,
                 mojom::ContextType context,
                 const GURL& url,
                 Feature::Platform platform,
                 int context_id,
                 bool check_developer_mode,
                 const ContextData& context_data) {
  if (!extension) {
    return false;
  }
  if (api_full_name == "declarativeNetRequest.testMatchOutcome") {
    return HasTestMatchOutcome(*extension);
  }
  // Firefox has no such event, and an add-on without clipboardWrite no
  // clipboard namespace.
  if (api_full_name == "clipboard.onClipboardDataChanged") {
    return !IsFirefoxAddOn(*extension);
  }
  // The permission is checked here, as a dependency on its feature would keep
  // Manifest V3 add-ons out (IsAvailableToFirefoxAddOn()).
  if (api_full_name == "webRequest.filterResponseData") {
    return HasFirefoxResponseFilters(*extension) &&
           extension->permissions_data()->HasAPIPermission(
               mojom::APIPermissionID::kWebRequestBlocking);
  }
  return IsFirefoxAddOn(*extension);
}

}  // namespace

Feature::FeatureDelegatedAvailabilityCheckMap CreateAvailabilityCheckMap() {
  Feature::FeatureDelegatedAvailabilityCheckMap map;
  for (std::string_view feature : kFeatures) {
    map.emplace(feature, &IsAvailable);
  }
  return map;
}

}  // namespace extensions::firefox_add_on_availability
