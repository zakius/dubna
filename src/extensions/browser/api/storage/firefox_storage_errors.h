// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_API_STORAGE_FIREFOX_STORAGE_ERRORS_H_
#define EXTENSIONS_BROWSER_API_STORAGE_FIREFOX_STORAGE_ERRORS_H_

#include <string>

#include "extensions/browser/api/storage/storage_area_namespace.h"

namespace extensions {

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): the error of a write to
// `storage_area` that Chromium refused with `error`. Over the area's quota a
// Firefox add-on gets Firefox's text, "QuotaExceededError: storage.session
// API call exceeded its quota limitations.", which add-ons and Firefox's tests
// look for. A write to managed storage has Firefox's read-only error. Other
// errors, and other extensions, keep Chromium's.
std::string FirefoxStorageError(const Extension* extension,
                                StorageAreaNamespace storage_area,
                                const std::string& error);

}  // namespace extensions

#endif  // EXTENSIONS_BROWSER_API_STORAGE_FIREFOX_STORAGE_ERRORS_H_
