// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/api/storage/firefox_storage_errors.h"

#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/manifest.h"
#include "extensions/common/manifest_constants.h"

namespace extensions {

namespace {

// Chromium's texts over a quota: session_storage_manager.cc's, and
// settings_storage_quota_enforcer.cc's for local and sync storage
// ("Resource::kQuotaBytes quota exceeded"), whose ValueStore status code
// doesn't reach the function.
constexpr char kSessionQuotaError[] =
    "Session storage quota bytes exceeded. Values were not stored.";
constexpr char kQuotaErrorEnd[] = " quota exceeded";

bool IsQuotaError(const std::string& error) {
  return error == kSessionQuotaError || base::EndsWith(error, kQuotaErrorEnd);
}

}  // namespace

bool MissingFirefoxManagedStorage(const Extension* extension,
                                  StorageAreaNamespace storage_area) {
  return storage_area == StorageAreaNamespace::kManaged && extension &&
         IsFirefoxAddOn(*extension) &&
         !extension->manifest()->FindPath(manifest_keys::kStorageManagedSchema);
}

std::string FirefoxStorageError(const Extension* extension,
                                StorageAreaNamespace storage_area,
                                const std::string& error) {
  if (!extension || !IsFirefoxAddOn(*extension)) {
    return error;
  }
  if (storage_area == StorageAreaNamespace::kManaged &&
      error == "This is a read-only store.") {
    return "storage.managed is read-only";
  }
  if (!IsQuotaError(error)) {
    return error;
  }
  // ExtensionStorage.sys.mjs, ExtensionStorageIDB.sys.mjs and
  // ExtensionStorageSync.sys.mjs.
  return base::StrCat({"QuotaExceededError: storage.",
                       StorageAreaToString(storage_area),
                       " API call exceeded its quota limitations."});
}

}  // namespace extensions
