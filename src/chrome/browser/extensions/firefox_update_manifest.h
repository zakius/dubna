// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_FIREFOX_UPDATE_MANIFEST_H_
#define CHROME_BROWSER_EXTENSIONS_FIREFOX_UPDATE_MANIFEST_H_

#include <optional>
#include <string>
#include <string_view>

#include "base/values.h"
#include "base/version.h"
#include "url/gurl.h"

namespace base {
class FilePath;
}

// Firefox add-ons (dubna's webextensions/README.md): an add-on that isn't on
// AMO names its own update server, a JSON update manifest, in its manifest's
// browser_specific_settings.gecko.update_url:
// {"addons": {"<Gecko ID>": {"updates": [{"version", "update_link",
// "update_hash", "applications": {"gecko": {"strict_min_version",
// "strict_max_version"}}}]}}} (Firefox's AddonUpdateChecker.sys.mjs).
namespace extensions {

class Extension;

struct FirefoxUpdate {
  base::Version version;
  GURL url;
  // "sha256:…", or empty.
  std::string hash;
};

// The gecko.update_url of a Firefox add-on, or null for one without it, which
// Firefox updates from AMO, and for any other extension. Firefox doesn't read
// Chromium's update_url, which some add-ons on AMO keep from their Chrome
// version.
const std::string* FindGeckoUpdateUrl(const Extension& extension);

// The highest update for `gecko_id` in the update manifest `answer` that is
// above `installed` and runs in this browser's Firefox version, if any. It has
// a valid URL. Passes over an entry that isn't as Firefox expects it.
std::optional<FirefoxUpdate> NewestFirefoxUpdate(
    const base::DictValue& answer,
    std::string_view gecko_id,
    const base::Version& installed);

// Whether `file` has the update_hash `hash`, an algorithm and its hexadecimal
// digest: "sha256:…". False for an algorithm other than SHA. Reads the file.
bool FileHasUpdateHash(const base::FilePath& file, const std::string& hash);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_FIREFOX_UPDATE_MANIFEST_H_
