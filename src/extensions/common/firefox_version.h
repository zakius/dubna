// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_COMMON_FIREFOX_VERSION_H_
#define EXTENSIONS_COMMON_FIREFOX_VERSION_H_

#include <string>
#include <string_view>
#include <vector>

#include "base/version.h"

namespace extensions {

class Extension;
class Manifest;
struct InstallWarning;

// Firefox add-ons (dubna's webextensions/README.md): the manifest's version
// and name as Firefox loads them. Other extensions keep Chromium's.

// Firefox loads any version string, with a warning when it isn't one to four
// numbers without leading zeros. Chromium refuses a suffix ("3.4resigned1",
// "0.5rc2", "1.3.4buildid20230720.091143"), a leading zero ("01", "099999"),
// more than four numbers ("1.2.3.4.5") or an empty first number (".",
// ".999999999"). Returns the version that the string's leading digits and dots
// make, an empty number as 0: "3.4", "1", "1.2.3.4.5", "0.0", "0.999999999".
// Invalid if `version` doesn't start with a digit or a dot, or has a number
// too large for Chromium.
base::Version ParseFirefoxVersion(std::string_view version);

// ParseFirefoxVersion() for a Firefox add-on (firefox_add_on.h). When that
// version's string isn't the manifest's, the manifest's becomes the add-on's
// version_name, which Chromium shows to the user, unless the manifest has its
// own. Returns an invalid version for any other extension.
base::Version LoadFirefoxVersion(const std::string& version,
                                 Extension* extension);

// Firefox cuts a name longer than 75 UTF-16 code units (JavaScript's
// slice()) to 75. Returns `name` so cut for a Firefox add-on, else `name`.
std::string LoadFirefoxName(const std::string& name,
                            const Extension& extension);

// Adds Firefox's warning for that cut to `warnings` when `manifest`'s name is
// longer: for AddFirefoxManifestWarnings() (firefox_manifest_warnings.h),
// which gives it to a Firefox add-on.
void AddFirefoxNameWarning(const Manifest& manifest,
                           std::vector<InstallWarning>* warnings);

// Adds Firefox's warning to `warnings` when `manifest`'s version isn't one to
// four numbers of up to 9 digits without leading zeros ("1.1pre1aa", "01",
// "1.2.3.4.5", "1000000000"), which Firefox loads all the same: for
// AddFirefoxManifestWarnings().
void AddFirefoxVersionWarning(const Manifest& manifest,
                              std::vector<InstallWarning>* warnings);

// The Firefox version that this browser stands for: Chromium's major version
// as Firefox's, "158.0". AMO reads the same version from the user agent that
// it gets (FirefoxUserAgent()), and add-ons the same major version from
// runtime.getBrowserInfo(), so the store, the add-on and the install agree.
// The two browsers release every four weeks with close numbers, and an
// add-on's version range names Firefox's releases.
std::string FirefoxAppVersion();

// Whether FirefoxAppVersion() is from `min_version` to `max_version`, as
// Mozilla compares versions ("58.0a1" < "58.0" < "58.0.1" < "58.*"). An empty
// one sets no limit.
bool IsInFirefoxVersionRange(std::string_view min_version,
                             std::string_view max_version);

// Firefox refuses an add-on whose browser_specific_settings.gecko (in
// Manifest V2 also the older applications.gecko) strict_min_version is above
// its version or strict_max_version below it. On Android, gecko_android's
// strict_min_version and strict_max_version each replace gecko's. For such a
// Firefox add-on, sets `error` to Firefox's error and returns false; returns
// true for any other extension.
bool CheckFirefoxVersionRange(const Extension& extension,
                              std::u16string* error);

}  // namespace extensions

#endif  // EXTENSIONS_COMMON_FIREFOX_VERSION_H_
