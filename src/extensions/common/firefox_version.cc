// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/common/firefox_version.h"

#include <stddef.h>
#include <stdint.h>

#include <algorithm>
#include <limits>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/version_info/version_info.h"
#include "build/build_config.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/firefox_gecko_id.h"
#include "extensions/common/install_warning.h"
#include "extensions/common/manifest.h"
#include "extensions/common/manifest_constants.h"
#include "extensions/common/manifest_handlers/version_name_info.h"

namespace extensions {

namespace {

// Firefox's ExtensionData.EXT_NAME_MAX_LEN.
constexpr size_t kFirefoxNameMaxLength = 75;

// One dot-separated part of a Mozilla version (nsVersionComparator), a
// number, a string, a number and a string: "1pre2b" is 1, "pre", 2, "b".
// Every field is optional; a string that is there comes before none.
struct VersionPart {
  int64_t number_a = 0;
  std::optional<std::string_view> string_b;
  int64_t number_c = 0;
  std::optional<std::string_view> string_d;
};

// Takes the leading digits off `text` and returns their number, 0 if none.
int64_t TakeNumber(std::string_view& text) {
  size_t end = std::min(text.find_first_not_of("0123456789"), text.size());
  int64_t number = 0;
  if (end > 0) {
    // Too many digits give the largest number.
    base::StringToInt64(text.substr(0, end), &number);
  }
  text.remove_prefix(end);
  return number;
}

VersionPart ParseVersionPart(std::string_view text) {
  VersionPart part;
  if (text == "*") {
    part.number_a = std::numeric_limits<int32_t>::max();
    return part;
  }
  part.number_a = TakeNumber(text);
  if (text.empty()) {
    return part;
  }
  // An old form: "1+" is "2pre".
  if (text[0] == '+') {
    ++part.number_a;
    part.string_b = "pre";
    return part;
  }
  size_t number_start = std::min(text.find_first_of("0123456789"), text.size());
  part.string_b = text.substr(0, number_start);
  text.remove_prefix(number_start);
  part.number_c = TakeNumber(text);
  if (!text.empty()) {
    part.string_d = text;
  }
  return part;
}

int CompareNumbers(int64_t a, int64_t b) {
  return a < b ? -1 : (a > b ? 1 : 0);
}

int CompareStrings(std::optional<std::string_view> a,
                   std::optional<std::string_view> b) {
  if (!a) {
    return b ? 1 : 0;
  }
  if (!b) {
    return -1;
  }
  return a->compare(*b);
}

int CompareVersionParts(const VersionPart& a, const VersionPart& b) {
  if (int result = CompareNumbers(a.number_a, b.number_a)) {
    return result;
  }
  if (int result = CompareStrings(a.string_b, b.string_b)) {
    return result;
  }
  if (int result = CompareNumbers(a.number_c, b.number_c)) {
    return result;
  }
  return CompareStrings(a.string_d, b.string_d);
}

// Below 0, 0 or above 0 as Mozilla's version `a` comes before, is or comes
// after `b`. A missing part is 0: "1" is "1.0".
int CompareFirefoxVersions(std::string_view a, std::string_view b) {
  std::vector<std::string_view> parts_a = base::SplitStringPiece(
      a, ".", base::KEEP_WHITESPACE, base::SPLIT_WANT_ALL);
  std::vector<std::string_view> parts_b = base::SplitStringPiece(
      b, ".", base::KEEP_WHITESPACE, base::SPLIT_WANT_ALL);
  for (size_t i = 0; i < std::max(parts_a.size(), parts_b.size()); ++i) {
    VersionPart part_a =
        ParseVersionPart(i < parts_a.size() ? parts_a[i] : std::string_view());
    VersionPart part_b =
        ParseVersionPart(i < parts_b.size() ? parts_b[i] : std::string_view());
    if (int result = CompareVersionParts(part_a, part_b)) {
      return result;
    }
  }
  return 0;
}

// `settings`' string `key`, or empty. Firefox takes an empty one as none.
std::string FindVersion(const base::DictValue* settings, std::string_view key) {
  const std::string* value = settings ? settings->FindString(key) : nullptr;
  return value ? *value : std::string();
}

}  // namespace

base::Version ParseFirefoxVersion(std::string_view version) {
  std::string_view numbers =
      version.substr(0, version.find_first_not_of("0123456789."));
  if (numbers.empty()) {
    return base::Version();
  }
  std::vector<uint32_t> components;
  for (std::string_view part : base::SplitStringPiece(
           numbers, ".", base::KEEP_WHITESPACE, base::SPLIT_WANT_ALL)) {
    unsigned number = 0;
    if (!part.empty() && !base::StringToUint(part, &number)) {
      return base::Version();
    }
    components.push_back(number);
  }
  return base::Version(std::move(components));
}

base::Version LoadFirefoxVersion(const std::string& version,
                                 Extension* extension) {
  if (!IsFirefoxAddOn(*extension)) {
    return base::Version();
  }
  base::Version parsed = ParseFirefoxVersion(version);
  if (!parsed.IsValid()) {
    return parsed;
  }
  // The version_name handler parses the manifest's own key later, and an
  // add-on has only one version name.
  if (parsed.GetString() != version &&
      !extension->manifest()->FindKey(manifest_keys::kVersionName)) {
    extension->SetManifestData(std::make_unique<VersionNameInfo>(version));
  }
  return parsed;
}

std::string LoadFirefoxName(const std::string& name,
                            const Extension& extension) {
  if (!IsFirefoxAddOn(extension)) {
    return name;
  }
  std::u16string utf16 = base::UTF8ToUTF16(name);
  if (utf16.size() <= kFirefoxNameMaxLength) {
    return name;
  }
  utf16.resize(kFirefoxNameMaxLength);
  return base::UTF16ToUTF8(utf16);
}

void AddFirefoxNameWarning(const Manifest& manifest,
                           std::vector<InstallWarning>* warnings) {
  const std::string* name = manifest.FindStringPath(manifest_keys::kName);
  if (!name || base::UTF8ToUTF16(*name).size() <= kFirefoxNameMaxLength) {
    return;
  }
  warnings->emplace_back(
      base::StrCat({"Reading manifest: Warning processing \"name\": must be "
                    "shorter than ",
                    base::NumberToString(kFirefoxNameMaxLength)}),
      manifest_keys::kName);
}

void AddFirefoxVersionWarning(const Manifest& manifest,
                              std::vector<InstallWarning>* warnings) {
  const std::string* version = manifest.FindStringPath(manifest_keys::kVersion);
  if (!version) {
    return;
  }
  // Firefox's versionString format: one to four numbers of up to 9 digits,
  // without leading zeros.
  std::vector<std::string_view> parts = base::SplitStringPiece(
      *version, ".", base::KEEP_WHITESPACE, base::SPLIT_WANT_ALL);
  bool simple = !parts.empty() && parts.size() <= 4;
  for (std::string_view part : parts) {
    bool digits = !part.empty() && part.size() <= 9 &&
                  std::ranges::all_of(part, base::IsAsciiDigit<char>);
    if (!digits || (part.size() > 1 && part[0] == '0')) {
      simple = false;
    }
  }
  if (simple) {
    return;
  }
  warnings->emplace_back(
      "Reading manifest: Warning processing version: version must be a "
      "version string consisting of at most 4 integers of at most 9 digits "
      "without leading zeros, and separated with dots",
      manifest_keys::kVersion);
}

std::string FirefoxAppVersion() {
  return version_info::GetMajorVersionNumber() + ".0";
}

bool IsInFirefoxVersionRange(std::string_view min_version,
                             std::string_view max_version) {
  const std::string version = FirefoxAppVersion();
  return (min_version.empty() ||
          CompareFirefoxVersions(version, min_version) >= 0) &&
         (max_version.empty() ||
          CompareFirefoxVersions(version, max_version) <= 0);
}

bool CheckFirefoxVersionRange(const Extension& extension,
                              std::u16string* error) {
  if (!IsFirefoxAddOn(extension)) {
    return true;
  }
  const base::DictValue& manifest = *extension.manifest()->value();
  const base::DictValue* gecko =
      manifest.FindDictByDottedPath("browser_specific_settings.gecko");
  // Firefox drops a Manifest V3 add-on's applications key.
  if (!gecko && extension.manifest()->manifest_version() < 3) {
    gecko = manifest.FindDictByDottedPath("applications.gecko");
  }
  std::string min_version = FindVersion(gecko, "strict_min_version");
  std::string max_version = FindVersion(gecko, "strict_max_version");
#if BUILDFLAG(IS_ANDROID)
  const base::DictValue* gecko_android =
      manifest.FindDictByDottedPath("browser_specific_settings.gecko_android");
  std::string android_min = FindVersion(gecko_android, "strict_min_version");
  std::string android_max = FindVersion(gecko_android, "strict_max_version");
  if (!android_min.empty()) {
    min_version = android_min;
  }
  if (!android_max.empty()) {
    max_version = android_max;
  }
#endif
  if (IsInFirefoxVersionRange(min_version, max_version)) {
    return true;
  }
  std::string id(GeckoId(manifest));
  if (id.empty()) {
    id = extension.id();
  }
  std::string message = base::StrCat(
      {"Add-on ", id, " is not compatible with application version."});
  if (!min_version.empty()) {
    base::StrAppend(&message, {" add-on minVersion: ", min_version, "."});
  }
  if (!max_version.empty()) {
    base::StrAppend(&message, {" add-on maxVersion: ", max_version, "."});
  }
  *error = base::UTF8ToUTF16(message);
  return false;
}

}  // namespace extensions
