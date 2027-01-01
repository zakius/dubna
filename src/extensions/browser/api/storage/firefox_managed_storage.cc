// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/api/storage/firefox_managed_storage.h"

#include <algorithm>
#include <string_view>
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

struct ManagedData {
  StorageFrontend::GetResult result;
  // The keys of `result`, those of a native manifest in the file's order, in
  // which Firefox's getKeys() gives them. A DictValue sorts its keys.
  std::vector<std::string> keys;
};

using ReadCallback = base::OnceCallback<void(ManagedData)>;

// The keys of the "data" of `json`, a native manifest that JSONReader took, in
// the file's order.
std::vector<std::string> DataKeysInOrder(std::string_view json) {
  std::vector<std::string> keys;
  int depth = 0;
  bool in_data = false;
  std::string last_string;
  for (size_t i = 0; i < json.size(); ++i) {
    switch (json[i]) {
      case '"': {
        const size_t start = i++;
        while (i < json.size() && json[i] != '"') {
          i += json[i] == '\\' ? 2 : 1;
        }
        std::optional<base::Value> string = base::JSONReader::Read(
            json.substr(start, i - start + 1), base::JSON_PARSE_RFC);
        last_string = string && string->is_string() ? string->GetString() : "";
        break;
      }
      case '{':
      case '[':
        ++depth;
        break;
      case '}':
      case ']':
        --depth;
        break;
      case ':':
        if (depth == 1) {
          in_data = last_string == "data";
          // The parser keeps the last of two.
          if (in_data) {
            keys.clear();
          }
        } else if (depth == 2 && in_data &&
                   !std::ranges::contains(keys, last_string)) {
          keys.push_back(last_string);
        }
        break;
    }
  }
  return keys;
}

// The data in the add-on's native manifest, if it has one.
std::optional<ManagedData> ReadManifestData(const std::string& gecko_id) {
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
    ManagedData managed;
    managed.result.data = std::move(*data);
    managed.keys = DataKeysInOrder(json);
    return managed;
  }
  return std::nullopt;
}

void OnManifestRead(ReadCallback callback, std::optional<ManagedData> managed) {
  if (!managed) {
    managed.emplace();
    managed->result.status.success = false;
    managed->result.status.error = "Managed storage manifest not found";
  }
  std::move(callback).Run(std::move(*managed));
}

void OnPolicyRead(const std::string& gecko_id,
                  ReadCallback callback,
                  StorageFrontend::GetResult policy) {
  if (!policy.status.success || !policy.data->empty()) {
    std::vector<std::string> keys;
    if (policy.data) {
      for (const auto [key, _] : *policy.data) {
        keys.push_back(key);
      }
    }
    std::move(callback).Run(
        ManagedData{.result = std::move(policy), .keys = std::move(keys)});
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

// All of the policy's values, or else of the native manifest's.
void Read(content::BrowserContext* context,
          scoped_refptr<const Extension> add_on,
          ReadCallback callback) {
  const std::string gecko_id = OwnGeckoId(*add_on);
  StorageFrontend::Get(context)->GetValues(
      std::move(add_on), StorageAreaNamespace::kManaged, /*keys=*/std::nullopt,
      base::BindOnce(&OnPolicyRead, gecko_id, std::move(callback)));
}

StorageFrontend::GetResult PickKeys(
    const std::optional<std::vector<std::string>>& keys,
    ManagedData managed) {
  StorageFrontend::GetResult result = std::move(managed.result);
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

StorageFrontend::GetKeysResult KeysOf(ManagedData managed) {
  StorageFrontend::GetKeysResult keys;
  keys.status = std::move(managed.result.status);
  if (managed.result.data) {
    keys.data.emplace();
    for (std::string& key : managed.keys) {
      keys.data->Append(std::move(key));
    }
  }
  return keys;
}

}  // namespace

void GetFirefoxManagedStorage(
    content::BrowserContext* context,
    scoped_refptr<const Extension> add_on,
    std::optional<std::vector<std::string>> keys,
    base::OnceCallback<void(StorageFrontend::GetResult)> callback) {
  Read(context, std::move(add_on),
       base::BindOnce(&PickKeys, std::move(keys)).Then(std::move(callback)));
}

void GetFirefoxManagedStorageKeys(
    content::BrowserContext* context,
    scoped_refptr<const Extension> add_on,
    base::OnceCallback<void(StorageFrontend::GetKeysResult)> callback) {
  Read(context, std::move(add_on),
       base::BindOnce(&KeysOf).Then(std::move(callback)));
}

}  // namespace extensions
