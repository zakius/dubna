// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_STORAGE_FIREFOX_PERSISTENT_STORAGE_H_
#define CHROME_BROWSER_STORAGE_FIREFOX_PERSISTENT_STORAGE_H_

class GURL;

namespace content {
class BrowserContext;
}

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): whether `origin` is a
// Firefox add-on's with the unlimitedStorage permission. The browser never
// evicts that storage, for any extension
// (ExtensionSpecialStoragePolicy::IsStorageUnlimited()), but as Firefox does,
// navigator.storage.persist() and persisted() say so to a Firefox add-on.
bool HasFirefoxPersistentStorage(content::BrowserContext* context,
                                 const GURL& origin);

}  // namespace extensions

#endif  // CHROME_BROWSER_STORAGE_FIREFOX_PERSISTENT_STORAGE_H_
