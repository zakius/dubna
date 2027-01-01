// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/api/storage/firefox_managed_storage.h"

#include <utility>

#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/location.h"
#include "base/logging.h"
#include "base/task/thread_pool.h"
#include "base/values.h"
#include "extensions/browser/api/storage/storage_area_namespace.h"
#include "extensions/browser/firefox_native_manifests.h"
#include "extensions/common/extension.h"

namespace extensions {

namespace {

using GetCallback = base::OnceCallback<void(StorageFrontend::GetResult)>;

// The data in the add-on's native manifest, if it has one.
std::optional<base::DictValue> ReadManifestData(const std::string& gecko_id) {
  for (const base::FilePath& path :
       FirefoxNativeManifestPaths(FirefoxNativeManifest::kManagedStorage,
                                  gecko_id, /*allow_user_level=*/true)) {
    std::string json;
    if (!base::ReadFileToString(path, &json)) {
      continue;
    }
    std::optional<base::DictValue> manifest =
        base::JSONReader::ReadDict(json, base::JSON_PARSE_RFC);
    if (!manifest) {
      LOG(WARNING) << path << " isn't valid JSON.";
      continue;
    }
    // Firefox's schema requires each of these (native_manifest.json).
    const std::string* name = manifest->FindString("name");
    const std::string* description = manifest->FindString("description");
    const std::string* type = manifest->FindString("type");
    base::DictValue* data = manifest->FindDict("data");
    if (!name || *name != gecko_id || !description || !type ||
        *type != "storage" || !data) {
      LOG(WARNING) << path << " isn't the managed storage manifest of "
                   << gecko_id;
      continue;
    }
    return std::move(*data);
  }
  return std::nullopt;
}

void OnManifestRead(GetCallback callback, std::optional<base::DictValue> data) {
  StorageFrontend::GetResult result;
  if (!data) {
    result.status.success = false;
    result.status.error = "Managed storage manifest not found";
  }
  result.data = std::move(data);
  std::move(callback).Run(std::move(result));
}

void OnPolicyRead(const std::string& gecko_id,
                  GetCallback callback,
                  StorageFrontend::GetResult policy) {
  if (!policy.status.success || !policy.data->empty()) {
    std::move(callback).Run(std::move(policy));
    return;
  }
  if (gecko_id.empty()) {
    OnManifestRead(std::move(callback), std::nullopt);
    return;
  }
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE,
      {base::MayBlock(), base::TaskPriority::USER_VISIBLE,
       base::TaskShutdownBehavior::CONTINUE_ON_SHUTDOWN},
      base::BindOnce(&ReadManifestData, gecko_id),
      base::BindOnce(&OnManifestRead, std::move(callback)));
}

StorageFrontend::GetResult PickKeys(
    const std::optional<std::vector<std::string>>& keys,
    StorageFrontend::GetResult result) {
  if (keys && result.data) {
    base::DictValue picked;
    for (const std::string& key : *keys) {
      if (const base::Value* value = result.data->Find(key)) {
        picked.Set(key, value->Clone());
      }
    }
    result.data = std::move(picked);
  }
  return result;
}

StorageFrontend::GetKeysResult KeysOf(StorageFrontend::GetResult result) {
  StorageFrontend::GetKeysResult keys;
  keys.status.success = result.status.success;
  keys.status.error = result.status.error;
  if (result.data) {
    keys.data.emplace();
    for (const auto [key, _] : *result.data) {
      keys.data->Append(key);
    }
  }
  return keys;
}

}  // namespace

void GetFirefoxManagedStorage(content::BrowserContext* context,
                              scoped_refptr<const Extension> add_on,
                              std::optional<std::vector<std::string>> keys,
                              GetCallback callback) {
  const std::string gecko_id = OwnGeckoId(*add_on);
  // All of the policy's values: one without `keys` is still a policy.
  StorageFrontend::Get(context)->GetValues(
      std::move(add_on), StorageAreaNamespace::kManaged, /*keys=*/std::nullopt,
      base::BindOnce(&OnPolicyRead, gecko_id,
                     base::BindOnce(&PickKeys, std::move(keys))
                         .Then(std::move(callback))));
}

void GetFirefoxManagedStorageKeys(
    content::BrowserContext* context,
    scoped_refptr<const Extension> add_on,
    base::OnceCallback<void(StorageFrontend::GetKeysResult)> callback) {
  GetFirefoxManagedStorage(
      context, std::move(add_on), /*keys=*/std::nullopt,
      base::BindOnce(&KeysOf).Then(std::move(callback)));
}

}  // namespace extensions
