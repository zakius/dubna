// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_COMMON_FIREFOX_OPTIONAL_PERMISSION_H_
#define EXTENSIONS_COMMON_FIREFOX_OPTIONAL_PERMISSION_H_

#include <string>
#include <string_view>
#include <vector>

#include "extensions/common/mojom/api_permission_id.mojom-shared.h"

namespace extensions {

class Extension;

// Whether the permission may be in a Firefox add-on's optional_permissions
// though Chromium's can't be optional: devtools and proxy, which an add-on then
// asks for with permissions.request().
bool IsOptionalForFirefoxAddOn(const Extension& extension,
                               mojom::APIPermissionID permission);

// Chromium has devtools as an internal permission: devtools_page alone gives
// it, and the names in a manifest's permissions that it doesn't know are left
// in `names`. This takes devtools out of a Firefox add-on's, and returns
// whether it is in optional_permissions. In permissions it means nothing more
// than devtools_page does.
bool TakeOptionalDevTools(const Extension& extension,
                          std::string_view key,
                          std::vector<std::string>* names);

// Whether a Firefox add-on's devtools_page waits until the user grants
// devtools, as it is only in the add-on's optional_permissions.
bool AsksForDevToolsLater(const Extension& extension);

// Whether a Manifest V3 Firefox add-on's `key` can't hold the permission, which
// Firefox takes only in optional_permissions (OptionalOnlyPermission in its
// manifest schema): userScripts in permissions. The add-on then doesn't have it
// until the user grants its permissions.request().
bool IsOptionalOnlyForFirefoxAddOn(const Extension& extension,
                                   std::string_view key,
                                   mojom::APIPermissionID permission);

// Whether a Firefox add-on gets the permission though Chromium keeps it from
// other Manifest V3 extensions: webRequestBlocking, which Chromium leaves to
// those that a policy installs.
bool IsAvailableToFirefoxAddOn(const Extension& extension,
                               mojom::APIPermissionID permission);

// Whether Firefox doesn't know the permission `name`, such as "offscreen", so
// that a Firefox add-on doesn't get it. An add-on whose manifest also names
// Chrome's permissions then takes the path that it takes in Firefox, as in
// `if (chrome.offscreen)`, and no prompt asks the user for them.
bool IsUnknownPermissionForFirefoxAddOn(const Extension& extension,
                                        std::string_view name);

// Whether `extension` is a Firefox add-on loaded unpacked that asks for one of
// the permissions Firefox keeps for Mozilla's own add-ons, such as
// networkStatus. It then doesn't load, with Firefox's `error`, so that its
// developer learns of it. This browser has none of them, and one from an .xpi
// loads without, as in Firefox.
bool HasFirefoxPrivilegedPermission(const Extension& extension,
                                    std::u16string* error);

// The warning for a permission that can only be optional.
inline constexpr char kFirefoxOptionalOnlyPermission[] =
    "Permission '*' can only be listed in optional_permissions. This "
    "permission will be omitted.";

}  // namespace extensions

#endif  // EXTENSIONS_COMMON_FIREFOX_OPTIONAL_PERMISSION_H_
