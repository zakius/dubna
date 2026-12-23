// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_HIDE_TABS_H_
#define CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_HIDE_TABS_H_

#include "extensions/browser/extension_function.h"

// Firefox add-ons (dubna's webextensions/README.md): Firefox's tabs.hide() and
// tabs.show(), on the desktop, where Firefox has them (firefox_hidden_tab.h).
namespace extensions {

// Gives the IDs of the tabs that it hid. As in Firefox, a tab that can't be
// hidden is left out of them, without an error.
class TabsHideFunction : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("tabs.hide", UNKNOWN)

 private:
  ~TabsHideFunction() override = default;
  ResponseAction Run() override;
};

class TabsShowFunction : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("tabs.show", UNKNOWN)

 private:
  ~TabsShowFunction() override = default;
  ResponseAction Run() override;
};

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_HIDE_TABS_H_
