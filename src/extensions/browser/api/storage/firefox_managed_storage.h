// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_API_STORAGE_FIREFOX_MANAGED_STORAGE_H_
#define EXTENSIONS_BROWSER_API_STORAGE_FIREFOX_MANAGED_STORAGE_H_

#include <optional>
#include <string>
#include <vector>

#include "base/functional/callback_forward.h"
#include "base/memory/scoped_refptr.h"
#include "extensions/browser/api/storage/storage_frontend.h"

namespace content {
class BrowserContext;
}

namespace extensions {

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): what storage.managed has
// for `add_on`, a Firefox add-on. As in Firefox, that is the policy for it, or
// without one the data in its native manifest, a file of an administrator's or
// of another program's (firefox_native_manifests.h). With neither, get() and
// getKeys() fail with Firefox's "Managed storage manifest not found", where
// Chromium gives an empty store.
//
// A policy is Chromium's, which needs storage.managed_schema in the add-on's
// manifest. The native manifest needs no schema. An unsigned .xpi gets none,
// since its Gecko ID may be another add-on's (OwnGeckoId()).
//
// `callback` gets the values of `keys`, or all of them without `keys`.
void GetFirefoxManagedStorage(
    content::BrowserContext* context,
    scoped_refptr<const Extension> add_on,
    std::optional<std::vector<std::string>> keys,
    base::OnceCallback<void(StorageFrontend::GetResult)> callback);

// The same for getKeys(), with a native manifest's keys in the file's order.
void GetFirefoxManagedStorageKeys(
    content::BrowserContext* context,
    scoped_refptr<const Extension> add_on,
    base::OnceCallback<void(StorageFrontend::GetKeysResult)> callback);

}  // namespace extensions

#endif  // EXTENSIONS_BROWSER_API_STORAGE_FIREFOX_MANAGED_STORAGE_H_
