// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_COMMON_FIREFOX_DATA_COLLECTION_H_
#define EXTENSIONS_COMMON_FIREFOX_DATA_COLLECTION_H_

#include <compare>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "base/containers/span.h"
#include "base/values.h"
#include "extensions/common/permissions/api_permission.h"
#include "extensions/common/permissions/set_disjunction_permission.h"

namespace extensions {

class APIPermissionSet;
class Extension;
class PermissionSet;

// Firefox add-ons (dubna's webextensions/README.md): the kinds of data that an
// add-on says it sends to its developer, data_collection_permissions in the
// manifest's browser_specific_settings.gecko, such as "locationInfo". The
// browser enforces nothing: they are the developer's word, which the user
// agrees to. An add-on asks permissions.getAll() whether the user did.
//
// Chromium's permission sets hold them as one internal permission with a list
// of names. So the install prompt, the prompt of an update that wants more,
// permissions.request(), the events and the profile treat them as they treat
// the other permissions.

// The permission's name, which the permission sets of the profile have.
inline constexpr char kFirefoxDataCollectionPermission[] =
    "firefoxDataCollection";

// Firefox's names (toolkit/components/extensions/schemas/manifest.json). Both
// lists of the manifest take the common ones. "none", which says that the
// add-on collects nothing, can only be required, and
// "technicalAndInteraction" can only be optional.
inline constexpr std::string_view kFirefoxCommonDataCollection[] = {
    "authenticationInfo",
    "bookmarksInfo",
    "browsingActivity",
    "financialAndPaymentInfo",
    "healthInfo",
    "locationInfo",
    "personalCommunications",
    "personallyIdentifyingInfo",
    "searchTerms",
    "websiteActivity",
    "websiteContent",
};
inline constexpr std::string_view kFirefoxNoDataCollection = "none";
inline constexpr std::string_view kFirefoxTechnicalData =
    "technicalAndInteraction";

// One name, in the form that SetDisjunctionPermission needs.
class FirefoxDataCollectionName {
 public:
  bool Check(const APIPermission::CheckParam* param) const;
  base::Value ToValue() const;
  bool FromValue(const base::Value& value);

  const std::string& name() const { return name_; }

  friend auto operator<=>(const FirefoxDataCollectionName&,
                          const FirefoxDataCollectionName&) = default;

 private:
  std::string name_;
};

class FirefoxDataCollectionPermission
    : public SetDisjunctionPermission<FirefoxDataCollectionName,
                                      FirefoxDataCollectionPermission> {
 public:
  explicit FirefoxDataCollectionPermission(const APIPermissionInfo* info);
  ~FirefoxDataCollectionPermission() override;

  // The names in the set.
  std::vector<std::string> GetNames() const;

  // APIPermission. An ID for each name, with the name as its parameter.
  PermissionIDSet GetPermissions() const override;
};

// Adds the manifest's data collection permissions to `required` and `optional`
// if `extension` is a Firefox add-on.
void ParseFirefoxDataCollection(const Extension& extension,
                                APIPermissionSet& required,
                                APIPermissionSet& optional);

// Whether the manifest of `extension`, a Firefox add-on, has `name` among the
// optional data collection permissions, which permissions.request() can ask
// for.
bool IsOptionalFirefoxDataCollection(const Extension& extension,
                                     std::string_view name);

// Whether the manifest of `extension`, a Firefox add-on, says that it collects
// nothing: "none" is among the required ones, and no other name is, for which
// Firefox ignores "none".
bool SaysNoFirefoxDataCollection(const Extension& extension);

// The names of data collection permissions in the manifest of `extension`, in
// its order, with the required ones first.
std::vector<std::string> GetManifestDataCollection(const Extension& extension);

// The names of data collection permissions in `set`, in alphabetical order.
std::vector<std::string> GetFirefoxDataCollection(const PermissionSet& set);

// A permission with `names`, or null for no name.
std::unique_ptr<APIPermission> CreateFirefoxDataCollection(
    base::span<const std::string> names);

// A set of the permission with `names`.
std::unique_ptr<const PermissionSet> CreateFirefoxDataCollectionSet(
    base::span<const std::string> names);

// `granted` and what the installed `extension` requires. An add-on that was
// there before this browser knew these permissions keeps running, as in
// Firefox: the browser disables one that requires more than was granted. The
// user is asked before an update that wants more replaces the add-on
// (firefox_xpi_installer.h), so nothing new gets past this.
std::unique_ptr<const PermissionSet> WithInstalledDataCollection(
    const Extension& extension,
    std::unique_ptr<const PermissionSet> granted);

// `set` without the data collection permissions.
std::unique_ptr<const PermissionSet> WithoutDataCollection(
    std::unique_ptr<const PermissionSet> set);

}  // namespace extensions

#endif  // EXTENSIONS_COMMON_FIREFOX_DATA_COLLECTION_H_
