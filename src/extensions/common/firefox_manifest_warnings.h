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
//   browser_action (Manifest V2) or action (Manifest V3), page_action, theme,
//   each entry of commands, of content_scripts and of web_accessible_resources,
//   and browser_specific_settings' gecko and gecko_android, or applications'
//   gecko (Manifest V2). Chromium ignores
//   those properties quietly.
// - A background without scripts, a page or a service worker, or with an empty
//   list of scripts. The add-on loads without a background.
// - A name longer than Firefox's 75 characters, which LoadFirefoxName()
//   (firefox_version.h) cuts.
// - A version that isn't Firefox's simple format of one to four numbers
//   (AddFirefoxVersionWarning()), which loads all the same.
// - browser_action, applications or user_scripts in Manifest V3, or action,
//   host_permissions or optional_host_permissions in Manifest V2, which Firefox
//   ignores: Firefox's warning replaces Chromium's.
//
// Takes away Chromium's warning on Linux that chrome_settings_overrides isn't
// for this platform: its search engine (firefox_search_engines.h) and home page
// (firefox_settings_overrides.h) work.
//
// Other extensions keep Chromium's warnings.
void AddFirefoxManifestWarnings(const Manifest& manifest,
                                std::vector<InstallWarning>* warnings);

}  // namespace extensions

#endif  // EXTENSIONS_COMMON_FIREFOX_MANIFEST_WARNINGS_H_
