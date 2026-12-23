// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_COMMON_FIREFOX_ADD_ON_H_
#define EXTENSIONS_COMMON_FIREFOX_ADD_ON_H_

#include "base/values.h"
#include "extensions/common/extension_id.h"
#include "extensions/common/mojom/manifest.mojom-shared.h"

namespace extensions {

class Extension;
class Manifest;

// Firefox add-ons (dubna's webextensions/README.md, "Firefox add-ons only"):
// whether `extension` gets Firefox's behaviour where Firefox and Chromium
// differ. Every other extension keeps Chromium's, since a Chrome Web Store
// extension may tell Chrome from Firefox by that behaviour.
//
// - Installed from a .xpi: always. The .xpi installer gives the add-on the ID
//   that its Gecko ID makes (firefox_gecko_id.h), and writes a Gecko ID from
//   the AMO signature into a manifest without one.
// - Installed from a .crx, the Chrome Web Store's or any other: never, even
//   with a Gecko ID in its manifest, as an extension that ships one manifest
//   to both stores has. A .crx's ID comes from its key.
// - Loaded unpacked: when its manifest has Firefox's own key, gecko in
//   browser_specific_settings or in the older applications. Only a developer
//   loads one, and adds the key to get Firefox's behaviour.
bool IsFirefoxAddOn(const Extension& extension);

// The same, of the extension that `manifest` is for, before the Extension
// exists.
bool IsFirefoxAddOn(const Manifest& manifest);

// The same, of the extension `extension_id` at `location` whose manifest's
// JSON is `manifest`, before the Manifest exists.
bool IsFirefoxAddOn(const base::DictValue& manifest,
                    mojom::ManifestLocation location,
                    const ExtensionId& extension_id);

// Whether an unpacked folder with `manifest` is a Firefox add-on, as
// IsFirefoxAddOn() says of it once loaded: for the checks that read the
// manifest before an Extension exists.
bool IsFirefoxAddOnManifest(const base::DictValue& manifest);

// Whether `extension` has webRequest.filterResponseData(): a Firefox add-on, or
// the uBlock Origin that is part of the browser (dubna#90). That one is
// Chromium's build of uBO, whose filters of pages and responses work wherever
// it finds the function. Its ID alone doesn't make an extension the browser's
// own: anyone can load a folder with uBO's public key in its manifest.
bool HasFirefoxResponseFilters(const Extension& extension);

}  // namespace extensions

#endif  // EXTENSIONS_COMMON_FIREFOX_ADD_ON_H_
