// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_COMMON_FIREFOX_BACKGROUND_H_
#define EXTENSIONS_COMMON_FIREFOX_BACKGROUND_H_

#include <optional>
#include <string>
#include <vector>

#include "extensions/common/extension_resource.h"
#include "url/gurl.h"

namespace extensions {

class Extension;
struct InstallWarning;

// Firefox add-ons (dubna's webextensions/README.md): the one background that
// Firefox runs, of the manifest's "background" keys. Chromium refuses a
// manifest with more than one; a Firefox add-on (firefox_add_on.h) loads, as
// in Firefox, with Firefox's warnings:
//
// - "page" and "scripts": the page runs.
// - "service_worker" and a page or scripts: the page or scripts run, unless
//   the first entry of "preferred_environment" that Firefox knows
//   ("document" or "service_worker", each other entry a warning) is
//   "service_worker". A manifest without "preferred_environment" gets a
//   warning that names it. These follow Firefox with background service
//   workers enabled, as this browser runs them.
// - "type" other than "classic" or "module" refuses the add-on, also with
//   scripts, which Chromium loads as classic scripts.
// - In Manifest V3, the page or scripts are an event page, whatever
//   "persistent" says, as in Firefox (Extension.persistentBackground).
//   Chromium refuses an event page that asks for webRequest, and doesn't
//   wake one for a blocking listener, so an add-on that asks for webRequest,
//   also as an optional permission, keeps a persistent page, as a Manifest
//   V2 one with the required permission does
//   (BackgroundInfo::LoadBackgroundPersistent()). An event page also starts
//   when the add-on loads after the browser's start (firefox_event_page.h).
//
// `page`, `scripts`, `service_worker` and `persistent` are what BackgroundInfo
// loaded from the manifest; the backgrounds that don't run are cleared.
// Returns false and sets `error` when Firefox refuses the manifest.
bool PickFirefoxBackground(Extension* extension,
                           GURL& page,
                           std::vector<ExtensionResource>& scripts,
                           std::optional<GURL>& service_worker,
                           bool& persistent,
                           std::u16string* error);

// Adds a warning, in the words of Chromium's error, for each file of
// `extension`'s background that isn't in its package. Chromium refuses such an
// extension. Firefox loads the add-on: its other scripts run, and a missing
// page or service worker leaves it without a background.
void WarnMissingFirefoxBackground(const Extension& extension,
                                  std::vector<InstallWarning>* warnings);

}  // namespace extensions

#endif  // EXTENSIONS_COMMON_FIREFOX_BACKGROUND_H_
