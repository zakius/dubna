// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/common/firefox_data_collection.h"

#include <algorithm>
#include <iterator>
#include <utility>

#include "base/strings/utf_string_conversions.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/manifest.h"
#include "extensions/common/mojom/api_permission_id.mojom-shared.h"
#include "extensions/common/permissions/api_permission_set.h"
#include "extensions/common/permissions/manifest_permission_set.h"
#include "extensions/common/permissions/permission_set.h"
#include "extensions/common/permissions/permissions_info.h"
#include "extensions/common/url_pattern_set.h"

namespace extensions {

namespace {

constexpr auto kDataCollection = mojom::APIPermissionID::kFirefoxDataCollection;

constexpr std::string_view kRequired = "required";
constexpr std::string_view kOptional = "optional";

bool IsDataCollection(std::string_view name) {
  return std::ranges::contains(kFirefoxCommonDataCollection, name) ||
         name == kFirefoxTechnicalData;
}

// The manifest's list `key`, "required" or "optional", or null.
const base::ListValue* FindManifestList(const Extension& extension,
                                        std::string_view key) {
  const base::DictValue& manifest = *extension.manifest()->value();
  const base::DictValue* gecko =
      manifest.FindDictByDottedPath("browser_specific_settings.gecko");
  // Firefox drops a Manifest V3 add-on's applications key.
  if (!gecko && extension.manifest_version() < 3) {
    gecko = manifest.FindDictByDottedPath("applications.gecko");
  }
  const base::DictValue* declared =
      gecko ? gecko->FindDict("data_collection_permissions") : nullptr;
  return declared ? declared->FindList(key) : nullptr;
}

// The names in the manifest's list `key`, each once. Firefox's schema drops
// "technicalAndInteraction" from the required ones.
std::vector<std::string> ReadManifestList(const Extension& extension,
                                          std::string_view key) {
  std::vector<std::string> names;
  const base::ListValue* list = FindManifestList(extension, key);
  if (!list) {
    return names;
  }
  for (const base::Value& value : *list) {
    const std::string* name = value.GetIfString();
    if (name && IsDataCollection(*name) &&
        (key == kOptional || *name != kFirefoxTechnicalData) &&
        !std::ranges::contains(names, *name)) {
      names.push_back(*name);
    }
  }
  return names;
}

}  // namespace

bool FirefoxDataCollectionName::Check(
    const APIPermission::CheckParam* param) const {
  // Nothing in the browser depends on one.
  return false;
}

base::Value FirefoxDataCollectionName::ToValue() const {
  return base::Value(name_);
}

bool FirefoxDataCollectionName::FromValue(const base::Value& value) {
  if (!value.is_string() || !IsDataCollection(value.GetString())) {
    return false;
  }
  name_ = value.GetString();
  return true;
}

FirefoxDataCollectionPermission::FirefoxDataCollectionPermission(
    const APIPermissionInfo* info)
    : SetDisjunctionPermission(info) {}

FirefoxDataCollectionPermission::~FirefoxDataCollectionPermission() = default;

std::vector<std::string> FirefoxDataCollectionPermission::GetNames() const {
  std::vector<std::string> names;
  for (const FirefoxDataCollectionName& name : data_set_) {
    names.push_back(name.name());
  }
  return names;
}

PermissionIDSet FirefoxDataCollectionPermission::GetPermissions() const {
  PermissionIDSet ids;
  for (const FirefoxDataCollectionName& name : data_set_) {
    ids.insert(kDataCollection, base::UTF8ToUTF16(name.name()));
  }
  return ids;
}

void ParseFirefoxDataCollection(const Extension& extension,
                                APIPermissionSet& required,
                                APIPermissionSet& optional) {
  if (!IsFirefoxAddOn(extension)) {
    return;
  }
  const std::vector<std::string> required_names =
      ReadManifestList(extension, kRequired);
  std::vector<std::string> optional_names =
      ReadManifestList(extension, kOptional);
  std::erase_if(optional_names, [&](const std::string& name) {
    return std::ranges::contains(required_names, name);
  });
  if (std::unique_ptr<APIPermission> permission =
          CreateFirefoxDataCollection(required_names)) {
    required.insert(std::move(permission));
  }
  if (std::unique_ptr<APIPermission> permission =
          CreateFirefoxDataCollection(optional_names)) {
    optional.insert(std::move(permission));
  }
}

bool IsOptionalFirefoxDataCollection(const Extension& extension,
                                     std::string_view name) {
  return std::ranges::contains(ReadManifestList(extension, kOptional), name);
}

bool SaysNoFirefoxDataCollection(const Extension& extension) {
  if (!IsFirefoxAddOn(extension)) {
    return false;
  }
  const base::ListValue* required = FindManifestList(extension, kRequired);
  return required && required->contains(kFirefoxNoDataCollection) &&
         ReadManifestList(extension, kRequired).empty();
}

std::vector<std::string> GetManifestDataCollection(const Extension& extension) {
  std::vector<std::string> names = ReadManifestList(extension, kRequired);
  std::ranges::move(ReadManifestList(extension, kOptional),
                    std::back_inserter(names));
  return names;
}

std::vector<std::string> GetFirefoxDataCollection(const PermissionSet& set) {
  for (const APIPermission* permission : set.apis()) {
    if (permission->id() == kDataCollection) {
      return static_cast<const FirefoxDataCollectionPermission*>(permission)
          ->GetNames();
    }
  }
  return {};
}

std::unique_ptr<APIPermission> CreateFirefoxDataCollection(
    base::span<const std::string> names) {
  if (names.empty()) {
    return nullptr;
  }
  base::ListValue list;
  for (const std::string& name : names) {
    list.Append(name);
  }
  std::unique_ptr<APIPermission> permission = PermissionsInfo::GetInstance()
                                                  ->GetByID(kDataCollection)
                                                  ->CreateAPIPermission();
  const base::Value value(std::move(list));
  return permission->FromValue(&value, /*error=*/nullptr,
                               /*unhandled_permissions=*/nullptr)
             ? std::move(permission)
             : nullptr;
}

std::unique_ptr<const PermissionSet> CreateFirefoxDataCollectionSet(
    base::span<const std::string> names) {
  APIPermissionSet apis;
  if (std::unique_ptr<APIPermission> permission =
          CreateFirefoxDataCollection(names)) {
    apis.insert(std::move(permission));
  }
  return std::make_unique<PermissionSet>(std::move(apis),
                                         ManifestPermissionSet(),
                                         URLPatternSet(), URLPatternSet());
}

std::unique_ptr<const PermissionSet> WithInstalledDataCollection(
    const Extension& extension,
    std::unique_ptr<const PermissionSet> granted) {
  APIPermissionSet required;
  APIPermissionSet optional;
  ParseFirefoxDataCollection(extension, required, optional);
  // Once a name was granted, the profile knows them, and one that is missing
  // there is a new one that nobody agreed to.
  if (required.empty() || !GetFirefoxDataCollection(*granted).empty()) {
    return granted;
  }
  return PermissionSet::CreateUnion(
      *granted, PermissionSet(std::move(required), ManifestPermissionSet(),
                              URLPatternSet(), URLPatternSet()));
}

std::unique_ptr<const PermissionSet> WithoutDataCollection(
    std::unique_ptr<const PermissionSet> set) {
  const std::vector<std::string> names = GetFirefoxDataCollection(*set);
  if (names.empty()) {
    return set;
  }
  return PermissionSet::CreateDifference(
      *set, *CreateFirefoxDataCollectionSet(names));
}

}  // namespace extensions
