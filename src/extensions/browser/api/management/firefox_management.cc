// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/api/management/firefox_management.h"

#include <optional>
#include <utility>

#include "base/functional/bind.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/common/api/management.h"
#include "extensions/common/extension.h"
#include "extensions/common/extension_set.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/firefox_data_collection.h"
#include "extensions/common/firefox_gecko_id.h"
#include "extensions/common/manifest.h"
#include "extensions/common/manifest_constants.h"
#include "extensions/common/mojom/context_type.mojom.h"
#include "extensions/common/mojom/event_dispatcher.mojom.h"

namespace extensions {

namespace {

bool SetUninstalledInfo(const base::DictValue& info,
                        content::BrowserContext* context,
                        mojom::ContextType context_type,
                        const Extension* extension,
                        const base::DictValue* listener_filter,
                        std::optional<base::ListValue>& event_args_out,
                        mojom::EventFilteringInfoPtr& event_filtering_info_out,
                        bool* dispatch_separate_event_out) {
  if (extension && IsFirefoxAddOn(*extension)) {
    event_args_out = base::ListValue().Append(info.Clone());
  }
  return true;
}

bool IsNotFirefoxAddOn(content::BrowserContext* context,
                       mojom::ContextType context_type,
                       const Extension* extension,
                       const base::DictValue* listener_filter,
                       std::optional<base::ListValue>& event_args_out,
                       mojom::EventFilteringInfoPtr& event_filtering_info_out,
                       bool* dispatch_separate_event_out) {
  return !extension || !IsFirefoxAddOn(*extension);
}

}  // namespace

ExtensionId FirefoxManagementTarget(content::BrowserContext* context,
                                    const Extension* caller,
                                    const std::string& id) {
  if (!caller || !IsFirefoxAddOn(*caller)) {
    return id;
  }
  ExtensionId from_gecko_id = ExtensionIdFromGeckoId(id);
  if (from_gecko_id.empty()) {
    return id;
  }
  const ExtensionSet installed =
      ExtensionRegistry::Get(context)->GenerateInstalledExtensionsSet();
  if (installed.Contains(from_gecko_id)) {
    return from_gecko_id;
  }
  // An add-on with a key has the key's ID. As in ExtensionIdForGeckoId(), a
  // Gecko ID that more than one add-on names stands for none.
  ExtensionId found;
  for (const auto& extension : installed) {
    if (GeckoId(*extension->manifest()->value()) == id) {
      if (!found.empty()) {
        return id;
      }
      found = extension->id();
    }
  }
  return found.empty() ? id : found;
}

bool IsSetEnabledRefused(const Extension* caller, const Extension& target) {
  return caller && IsFirefoxAddOn(*caller) && !target.is_theme() &&
         !Manifest::IsPolicyLocation(caller->location());
}

bool IsDisablingRefused(const Extension* caller, const Extension& target) {
  return caller && IsFirefoxAddOn(*caller) &&
         Manifest::IsPolicyLocation(target.location());
}

void SetFirefoxExtensionInfo(const Extension* caller,
                             const Extension& target,
                             api::management::ExtensionInfo& info) {
  // Not a permission that an add-on asks for by a name.
  std::erase(info.permissions, kFirefoxDataCollectionPermission);
  if (!caller || !IsFirefoxAddOn(*caller)) {
    return;
  }
  if (!target.manifest()->FindKey(manifest_keys::kShortName)) {
    info.short_name.clear();
  }
  if (info.homepage_url && info.homepage_url->empty()) {
    info.homepage_url.reset();
  }
}

Event::WillDispatchCallback FirefoxUninstalledInfo(base::DictValue info) {
  return base::BindRepeating(&SetUninstalledInfo, std::move(info));
}

Event::WillDispatchCallback NotForFirefoxAddOns() {
  return base::BindRepeating(&IsNotFirefoxAddOn);
}

}  // namespace extensions
