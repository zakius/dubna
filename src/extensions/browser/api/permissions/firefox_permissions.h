// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_API_PERMISSIONS_FIREFOX_PERMISSIONS_H_
#define EXTENSIONS_BROWSER_API_PERMISSIONS_FIREFOX_PERMISSIONS_H_

#include <optional>
#include <string>

namespace extensions {

class Extension;
class PermissionSet;

namespace api::permissions {
struct Permissions;
}  // namespace api::permissions

namespace permissions_api_helpers {
struct UnpackPermissionSetResult;
}  // namespace permissions_api_helpers

// Firefox add-ons (dubna's webextensions/README.md): what permissions.* tells
// an add-on, as in Firefox's ext-permissions.js. What a permission grants, the
// prompt and the user gesture stay Chromium's. Each function leaves another
// extension's values as they are. firefox_data_collection.h has the data
// collection permissions.

// Makes `packed`, which the add-on gets for `set`, Firefox's: the permissions
// and origins in the manifest's order, no origins of a Manifest V2 add-on's
// content scripts, which aren't permissions there, and the data collection
// permissions in a list of their own.
void SetFirefoxPermissions(const Extension& extension,
                           const PermissionSet& set,
                           api::permissions::Permissions& packed);

// Moves the origins that only a Manifest V2 add-on's content scripts name to
// the undeclared ones of `asked`, what an add-on's call names.
void DropContentScriptOrigins(
    const Extension& extension,
    permissions_api_helpers::UnpackPermissionSetResult& asked);

// Adds to `asked` the data collection permissions that a call names, sorted by
// the manifest as the other permissions.
void AddDataCollection(
    const Extension& extension,
    const api::permissions::Permissions& permissions,
    permissions_api_helpers::UnpackPermissionSetResult& asked);

// request(): why Firefox refuses it, if it does. `permissions` is what the
// add-on passed, and `asked` the same, sorted by the manifest.
std::optional<std::string> FirefoxPermissionsRequestError(
    const Extension& extension,
    const api::permissions::Permissions& permissions,
    const permissions_api_helpers::UnpackPermissionSetResult& asked);

// remove(): leaves in `asked` what Firefox would act on. It removes what the
// add-on was granted at run time and ignores the rest, where Chromium refuses
// the call. Firefox can also remove a Manifest V3 add-on's required origins:
// Chromium can't, and its refusal stays.
void KeepRemovablePermissions(
    const Extension& extension,
    permissions_api_helpers::UnpackPermissionSetResult& asked);

}  // namespace extensions

#endif  // EXTENSIONS_BROWSER_API_PERMISSIONS_FIREFOX_PERMISSIONS_H_
