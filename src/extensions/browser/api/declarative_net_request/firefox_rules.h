// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_API_DECLARATIVE_NET_REQUEST_FIREFOX_RULES_H_
#define EXTENSIONS_BROWSER_API_DECLARATIVE_NET_REQUEST_FIREFOX_RULES_H_

#include <optional>
#include <string>
#include <vector>

#include "extensions/common/api/declarative_net_request.h"

class ExtensionFunction;

namespace extensions {

class Extension;

namespace declarative_net_request {

// Firefox add-ons (dubna's webextensions/README.md): what the functions of
// declarativeNetRequest do differently for an add-on that IsFirefoxAddOn()
// names.

// Prepares the `rules` that a call of updateSessionRules() (when
// `session_rules`) or updateDynamicRules() adds: gives a rule without a
// priority the 1 that Firefox shows, and returns Firefox's error of the first
// rule that it refuses, if there is one. These are the checks of
// ExtensionDNR.sys.mjs's RuleValidator and of its schema, in their order.
//
// It only looks at each rule alone. IndexedRule still checks every rule after
// this, and SetFirefoxFunctionError() gives Firefox's text for what only the
// engine finds: an ID used twice, a regexFilter that isn't valid and too many
// rules.
std::optional<std::string> PrepareFirefoxRules(
    const Extension& extension,
    std::vector<api::declarative_net_request::Rule>& rules,
    bool session_rules);

// Translate only the copy returned by getDynamicRules or getSessionRules.
void ShowFirefoxRedirects(
    const Extension& extension,
    std::vector<api::declarative_net_request::Rule>& rules);

// Takes the IDs that both lists of an updateStaticRules() call have out of
// them: Firefox leaves such a rule as it is, where Chromium disables it.
void DropIdsInBothLists(std::optional<std::vector<int>>& disable,
                        std::optional<std::vector<int>>& enable);

// The error of testMatchOutcome() for `extension` when it is a Firefox add-on
// without the declarativeNetRequestFeedback permission. Such an add-on only
// has the function at all when it may ask for the permission
// (firefox_add_on_availability.cc).
std::optional<std::string> FirefoxTestPermissionError(
    const Extension& extension);

// Whether `function` is a Firefox add-on's and came before the add-on's
// rulesets have loaded. It then runs again once they have, as Firefox's
// functions wait, where Chromium answers as if there were no rulesets.
bool RunsAfterFirefoxRulesetsLoad(ExtensionFunction* function);

}  // namespace declarative_net_request
}  // namespace extensions

#endif  // EXTENSIONS_BROWSER_API_DECLARATIVE_NET_REQUEST_FIREFOX_RULES_H_
