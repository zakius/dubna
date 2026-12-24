// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_TAB_SUCCESSION_H_
#define CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_TAB_SUCCESSION_H_

#include <optional>
#include <string>

#include "extensions/browser/extension_function.h"

namespace tabs {
class TabInterface;
}

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): Firefox's successors of
// tabs in the tabs API (chrome/browser/ui/tabs/firefox_tab_successors.h).
// Chrome extensions see neither the function nor successorTabId.

// tabs.moveInSuccession(tabIds, tabId, {append, insert}): makes the tabs
// follow each other, in the order of the array, before tabId or after it.
class TabsMoveInSuccessionFunction : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("tabs.moveInSuccession", UNKNOWN)

 protected:
  ~TabsMoveInSuccessionFunction() override = default;

  // ExtensionFunction:
  ResponseAction Run() override;
};

// tabs.update()'s successorTabId for `tab`; -1 clears it. Returns the error,
// if any.
std::optional<std::string> SetFirefoxSuccessorTabId(
    const ExtensionFunction& function,
    ::tabs::TabInterface& tab,
    int successor_tab_id);

// The error that SetFirefoxSuccessorTabId() would return, if any, without a
// change.
std::optional<std::string> FirefoxSuccessorTabIdError(
    const ExtensionFunction& function,
    ::tabs::TabInterface& tab,
    int successor_tab_id);

// tabs.Tab's successorTabId: -1 for none. `tab` may be null.
int FirefoxSuccessorTabId(const ::tabs::TabInterface* tab);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_TAB_SUCCESSION_H_
