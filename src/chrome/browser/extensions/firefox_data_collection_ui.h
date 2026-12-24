// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_FIREFOX_DATA_COLLECTION_UI_H_
#define CHROME_BROWSER_EXTENSIONS_FIREFOX_DATA_COLLECTION_UI_H_

#include <string>
#include <string_view>

namespace content {
class BrowserContext;
}

namespace extensions {

class Extension;
class InstallPromptData;

namespace api::developer_private {
struct ExtensionInfo;
struct FirefoxDataPermissionUpdate;
}  // namespace api::developer_private

// Firefox add-ons (dubna's webextensions/README.md): what the install prompt
// and chrome://extensions show of an add-on's data collection permissions
// (firefox_data_collection.h), besides the line with the required ones
// (firefox_data_collection_message.h). The words are Firefox's.

// Whether `prompt` installs an add-on that can ask for the
// technicalAndInteraction permission. As in Firefox, its install prompt has a
// checkbox for it, which is on at first (firefox_technical_data.h).
bool AsksForTechnicalData(const InstallPromptData& prompt);

// "Share location information with extension developer" for "locationInfo".
std::u16string FirefoxDataCollectionLabel(std::string_view name);

// Adds to the install prompt `prompt` of `extension`, after its permissions,
// that the developer says it collects nothing, if the manifest says so.
void AddNoDataCollectionLine(const Extension* extension,
                             InstallPromptData& prompt);

// Adds to `info`, which chrome://extensions shows of `extension`, its optional
// data collection permissions, each of which gets a switch, or that it
// collects nothing.
void AddFirefoxDataPermissions(const Extension& extension,
                               api::developer_private::ExtensionInfo& info);

// The user turned a switch: gives `extension` the permission or takes it back,
// with permissions.onAdded or onRemoved. Nothing for one that isn't among the
// add-on's optional ones.
void SetFirefoxDataPermission(
    content::BrowserContext* context,
    const Extension& extension,
    const api::developer_private::FirefoxDataPermissionUpdate& update);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_FIREFOX_DATA_COLLECTION_UI_H_
