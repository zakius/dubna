// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_API_MANAGEMENT_FIREFOX_MANAGEMENT_H_
#define EXTENSIONS_BROWSER_API_MANAGEMENT_FIREFOX_MANAGEMENT_H_

#include <string>

#include "base/values.h"
#include "extensions/browser/event_router.h"
#include "extensions/common/extension_id.h"

namespace content {
class BrowserContext;
}  // namespace content

namespace extensions {

class Extension;

namespace api::management {
struct ExtensionInfo;
}  // namespace api::management

// Firefox add-ons (dubna's webextensions/README.md): what management.* tells
// an add-on, as in Firefox's ext-management.js. `caller` is the extension that
// calls, null for a page of the browser's own; another extension's calls stay
// Chromium's.

// The extension ID that `id` stands for: a Firefox add-on may name another by
// its Gecko ID, as with runtime.sendMessage(). Else `id`.
ExtensionId FirefoxManagementTarget(content::BrowserContext* context,
                                    const Extension* caller,
                                    const std::string& id);

// Whether setEnabled() refuses `caller`: in Firefox, an add-on switches only
// themes on and off, unless a policy installed it.
bool IsSetEnabledRefused(const Extension* caller, const Extension& target);

// setEnabled()'s error then.
inline constexpr char kFirefoxSetEnabledError[] =
    "setEnabled can only be used for themes or by addons installed by "
    "enterprise policy";

// Whether setEnabled(id, false) refuses `caller` because a policy installed
// `target` for good. Chromium lets an extension that a policy installed turn
// such a one off.
bool IsDisablingRefused(const Extension* caller, const Extension& target);

// Makes `info`, what `caller` gets about `target`, Firefox's: a shortName only
// from the manifest, and a homepageUrl only when there is one. Every caller's
// goes without the internal permission of firefox_data_collection.h.
void SetFirefoxExtensionInfo(const Extension* caller,
                             const Extension& target,
                             api::management::ExtensionInfo& info);

// For management.onUninstalled, whose argument is the extension's ID: a
// Firefox add-on's listeners get `info`, the whole ExtensionInfo, instead.
Event::WillDispatchCallback FirefoxUninstalledInfo(base::DictValue info);

// For an event that Firefox add-ons don't get.
Event::WillDispatchCallback NotForFirefoxAddOns();

}  // namespace extensions

#endif  // EXTENSIONS_BROWSER_API_MANAGEMENT_FIREFOX_MANAGEMENT_H_
