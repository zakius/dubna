// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/firefox_update_manifest.h"

#include <stdint.h>

#include <utility>
#include <vector>

#include "base/files/file.h"
#include "base/files/file_path.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "crypto/hash.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/firefox_version.h"
#include "extensions/common/manifest.h"

namespace extensions {

namespace {

// Whether an update with `applications` runs in this browser's Firefox
// version. One without the key runs in any, one without gecko in none.
bool RunsHere(const base::DictValue* applications) {
  if (!applications) {
    return true;
  }
  const base::DictValue* gecko = applications->FindDict("gecko");
  if (!gecko) {
    return false;
  }
  const std::string* min_version = gecko->FindString("strict_min_version");
  const std::string* max_version = gecko->FindString("strict_max_version");
  return IsInFirefoxVersionRange(min_version ? *min_version : std::string(),
                                 max_version ? *max_version : std::string());
}

std::optional<crypto::hash::HashKind> ParseHashKind(std::string_view name) {
  if (name == "sha1") {
    return crypto::hash::kSha1;
  }
  if (name == "sha256") {
    return crypto::hash::kSha256;
  }
  if (name == "sha384") {
    return crypto::hash::kSha384;
  }
  if (name == "sha512") {
    return crypto::hash::kSha512;
  }
  return std::nullopt;
}

}  // namespace

const std::string* FindGeckoUpdateUrl(const Extension& extension) {
  if (!IsFirefoxAddOn(extension)) {
    return nullptr;
  }
  const base::DictValue& manifest = *extension.manifest()->value();
  const std::string* url = manifest.FindStringByDottedPath(
      "browser_specific_settings.gecko.update_url");
  // Firefox drops a Manifest V3 add-on's applications key.
  if (url || extension.manifest()->manifest_version() >= 3) {
    return url;
  }
  return manifest.FindStringByDottedPath("applications.gecko.update_url");
}

std::optional<FirefoxUpdate> NewestFirefoxUpdate(
    const base::DictValue& answer,
    std::string_view gecko_id,
    const base::Version& installed) {
  // Not a dotted path: a Gecko ID has dots.
  const base::DictValue* add_ons = answer.FindDict("addons");
  const base::DictValue* add_on =
      add_ons ? add_ons->FindDict(gecko_id) : nullptr;
  const base::ListValue* updates =
      add_on ? add_on->FindList("updates") : nullptr;
  if (!updates) {
    return std::nullopt;
  }
  std::optional<FirefoxUpdate> newest;
  for (const base::Value& entry : *updates) {
    const base::DictValue* update = entry.GetIfDict();
    const std::string* version =
        update ? update->FindString("version") : nullptr;
    const std::string* link =
        update ? update->FindString("update_link") : nullptr;
    if (!version || !link || !RunsHere(update->FindDict("applications"))) {
      continue;
    }
    base::Version parsed = ParseFirefoxVersion(*version);
    GURL url(*link);
    if (!parsed.IsValid() || !url.is_valid() ||
        parsed <= (newest ? newest->version : installed)) {
      continue;
    }
    const std::string* hash = update->FindString("update_hash");
    newest = FirefoxUpdate{.version = std::move(parsed),
                           .url = std::move(url),
                           .hash = hash ? *hash : std::string()};
  }
  return newest;
}

bool FileHasUpdateHash(const base::FilePath& file, const std::string& hash) {
  const std::optional<std::pair<std::string_view, std::string_view>> parts =
      base::SplitStringOnce(hash, ':');
  const std::optional<crypto::hash::HashKind> kind =
      parts ? ParseHashKind(parts->first) : std::nullopt;
  if (!kind) {
    return false;
  }
  base::File opened(file, base::File::FLAG_OPEN | base::File::FLAG_READ);
  std::vector<uint8_t> digest(crypto::hash::DigestSizeForHashKind(*kind));
  return crypto::hash::HashFile(*kind, &opened, digest) &&
         base::EqualsCaseInsensitiveASCII(base::HexEncode(digest),
                                          parts->second);
}

}  // namespace extensions
