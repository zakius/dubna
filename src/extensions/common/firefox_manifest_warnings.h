// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_COMMON_FIREFOX_MANIFEST_WARNINGS_H_
#define EXTENSIONS_COMMON_FIREFOX_MANIFEST_WARNINGS_H_

#include <vector>

namespace extensions {

class Manifest;
struct InstallWarning;

// Firefox add-ons (dubna's webextensions/README.md): Firefox's manifest
// warnings where Chromium gives none. For a Firefox add-on (firefox_add_on.h),
// adds to `warnings`, in Firefox's words:
//
// - Each property that Firefox's schema doesn't know in background,
//   browser_action (Manifest V2) or action (Manifest V3), page_action, each
//   entry of commands, and browser_specific_settings' gecko and
//   gecko_android. Chromium ignores those properties quietly.
// - A name longer than Firefox's 75 characters, which LoadFirefoxName()
//   (firefox_version.h) cuts.
//
// Other extensions keep Chromium's warnings.
void AddFirefoxManifestWarnings(const Manifest& manifest,
                                std::vector<InstallWarning>* warnings);

}  // namespace extensions

#endif  // EXTENSIONS_COMMON_FIREFOX_MANIFEST_WARNINGS_H_
