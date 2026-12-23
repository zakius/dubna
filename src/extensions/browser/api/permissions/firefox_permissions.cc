// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/api/permissions/firefox_permissions.h"

#include <algorithm>
#include <set>
#include <string_view>
#include <utility>
#include <vector>

#include "base/strings/strcat.h"
#include "base/values.h"
#include "extensions/browser/api/permissions/permissions_api_helpers.h"
#include "extensions/common/api/permissions.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/manifest.h"
#include "extensions/common/permissions/permission_set.h"
#include "extensions/common/url_pattern.h"
#include "extensions/common/url_pattern_set.h"

namespace extensions {

namespace {

using permissions_api_helpers::UnpackPermissionSetResult;

// Firefox's one optional-only permission here: it can't be asked for together
// with another one.
constexpr std::string_view kUserScripts = "userScripts";

// `pattern` as a permission set holds it, or `pattern` itself for an API
// permission's name.
std::string AsGranted(const std::string& pattern) {
  URLPattern parsed(Extension::kValidHostPermissionSchemes);
  if (parsed.Parse(pattern) != URLPattern::ParseResult::kSuccess) {
    return pattern;
  }
  parsed.SetPath("/*");
  return parsed.GetAsString();
}

// The permissions and origins of the manifest, required ones first.
std::vector<std::string> ManifestOrder(const Extension& extension) {
  std::vector<std::string> order;
  for (const char* key :
       {"permissions", "host_permissions", "optional_permissions",
        "optional_host_permissions"}) {
    const base::ListValue* list = extension.manifest()->value()->FindList(key);
    if (!list) {
      continue;
    }
    for (const base::Value& entry : *list) {
      if (entry.is_string()) {
        order.push_back(AsGranted(entry.GetString()));
      }
    }
  }
  return order;
}

// Those that the manifest doesn't name go last, in the order they had.
void SortBy(const std::vector<std::string>& order,
            std::vector<std::string>& values) {
  std::ranges::stable_sort(values, {}, [&order](const std::string& value) {
    return std::ranges::find(order, value) - order.begin();
  });
}

std::set<std::string> AsStrings(const URLPatternSet& patterns) {
  std::set<std::string> strings;
  for (const URLPattern& pattern : patterns) {
    strings.insert(pattern.GetAsString());
  }
  return strings;
}

// Whether the manifest lets the add-on ask for the data collection permission
// `name`.
bool IsOptionalDataCollection(const Extension& extension,
                              const std::string& name) {
  const base::ListValue* optional =
      extension.manifest()->value()->FindListByDottedPath(
          "browser_specific_settings.gecko.data_collection_permissions."
          "optional");
  return optional && optional->contains(name);
}

}  // namespace

void SetFirefoxPermissions(const Extension& extension,
                           const PermissionSet& set,
                           api::permissions::Permissions& packed) {
  if (!IsFirefoxAddOn(extension)) {
    return;
  }
  std::vector<std::string> order = ManifestOrder(extension);
  if (packed.permissions) {
    SortBy(order, *packed.permissions);
  }
  packed.origins.emplace();
  for (const URLPattern& pattern : extension.manifest_version() < 3
                                       ? set.explicit_hosts()
                                       : set.effective_hosts()) {
    packed.origins->push_back(pattern.GetAsString());
  }
  SortBy(order, *packed.origins);
  packed.data_collection.emplace();
}

void DropContentScriptOrigins(const Extension& extension,
                              UnpackPermissionSetResult& asked) {
  if (!IsFirefoxAddOn(extension) || extension.manifest_version() >= 3) {
    return;
  }
  std::set<std::string> declared = AsStrings(asked.required_explicit_hosts);
  declared.merge(AsStrings(asked.optional_explicit_hosts));
  URLPatternSet kept;
  for (const URLPattern& pattern : asked.required_scriptable_hosts) {
    if (declared.contains(pattern.GetAsString())) {
      kept.AddPattern(pattern);
    } else {
      asked.unlisted_hosts.AddPattern(pattern);
    }
  }
  asked.required_scriptable_hosts = std::move(kept);
}

bool HasDataCollection(const Extension& extension,
                       const api::permissions::Permissions& permissions) {
  return IsFirefoxAddOn(extension) && permissions.data_collection &&
         !permissions.data_collection->empty();
}

std::optional<std::string> FirefoxPermissionsRequestError(
    const Extension& extension,
    const api::permissions::Permissions& permissions,
    const UnpackPermissionSetResult& asked) {
  if (!IsFirefoxAddOn(extension)) {
    return std::nullopt;
  }
  if (!asked.unlisted_apis.empty()) {
    return base::StrCat({"Cannot request permission ",
                         (*asked.unlisted_apis.begin())->name(),
                         " since it was not declared in optional_permissions"});
  }
  size_t count = 0;
  bool user_scripts = false;
  if (permissions.permissions) {
    count += permissions.permissions->size();
    user_scripts =
        std::ranges::contains(*permissions.permissions, kUserScripts);
  }
  count += permissions.origins ? permissions.origins->size() : 0;
  count +=
      permissions.data_collection ? permissions.data_collection->size() : 0;
  if (user_scripts && count > 1) {
    return base::StrCat({"Cannot request permission ", kUserScripts,
                         " with another permission"});
  }
  if (!asked.unlisted_hosts.is_empty()) {
    return base::StrCat({"Cannot request origin permission for ",
                         asked.unlisted_hosts.begin()->GetAsString(),
                         " since it was not declared in the manifest"});
  }
  if (permissions.data_collection) {
    for (const std::string& name : *permissions.data_collection) {
      if (!IsOptionalDataCollection(extension, name)) {
        return base::StrCat({"Cannot request data collection permission ", name,
                             " since it was not declared in "
                             "data_collection_permissions.optional"});
      }
    }
  }
  return std::nullopt;
}

void KeepRemovablePermissions(const Extension& extension,
                              UnpackPermissionSetResult& asked) {
  if (!IsFirefoxAddOn(extension)) {
    return;
  }
  asked.unlisted_apis.clear();
  asked.unlisted_hosts.ClearPatterns();
  asked.required_apis.clear();
  if (extension.manifest_version() < 3) {
    asked.required_explicit_hosts.ClearPatterns();
    asked.required_scriptable_hosts.ClearPatterns();
  }
}

}  // namespace extensions
