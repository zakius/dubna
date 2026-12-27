// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_FIREFOX_TECHNICAL_DATA_H_
#define EXTENSIONS_BROWSER_FIREFOX_TECHNICAL_DATA_H_

#include <optional>

namespace content {
class BrowserContext;
}

namespace extensions {

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): saves what the user
// answered in the install prompt of `extension` to its checkbox for the
// technicalAndInteraction data collection permission
// (firefox_data_collection.h). CrxInstaller calls it before the add-on is
// there, so that the add-on has the permission, or not, from its start.
// Nothing changes without an `allowed`: the prompt had no checkbox.
void SaveFirefoxTechnicalData(content::BrowserContext* context,
                              const Extension& extension,
                              std::optional<bool> allowed);

}  // namespace extensions

#endif  // EXTENSIONS_BROWSER_FIREFOX_TECHNICAL_DATA_H_
