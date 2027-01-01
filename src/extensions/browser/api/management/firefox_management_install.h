// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_API_MANAGEMENT_FIREFOX_MANAGEMENT_INSTALL_H_
#define EXTENSIONS_BROWSER_API_MANAGEMENT_FIREFOX_MANAGEMENT_INSTALL_H_

#include <string>

#include "extensions/browser/extension_function.h"

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): Firefox's
// management.install(), which installs a static theme from a URL. Firefox takes
// only a file that Mozilla signed, without asking the user. This browser also
// installs unsigned ones, so the user gets the install prompt. Firefox for
// Android has no install().
class ManagementInstallFunction : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("management.install", UNKNOWN)

 private:
  ~ManagementInstallFunction() override = default;
  ResponseAction Run() override;

  // `gecko_id` is the theme's, or empty when it didn't install.
  void OnInstalled(const std::string& gecko_id);
};

}  // namespace extensions

#endif  // EXTENSIONS_BROWSER_API_MANAGEMENT_FIREFOX_MANAGEMENT_INSTALL_H_
