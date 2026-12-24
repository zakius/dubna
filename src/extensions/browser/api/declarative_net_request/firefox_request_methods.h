// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_API_DECLARATIVE_NET_REQUEST_FIREFOX_REQUEST_METHODS_H_
#define EXTENSIONS_BROWSER_API_DECLARATIVE_NET_REQUEST_FIREFOX_REQUEST_METHODS_H_

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "extensions/browser/api/declarative_net_request/flat/extension_ruleset_generated.h"
#include "extensions/common/api/declarative_net_request.h"

namespace extensions::declarative_net_request {

// Firefox add-ons (dubna's webextensions/README.md): their rules may name any
// request method, such as "propfind". Chromium's have a list of methods, each
// with a bit in the index, and the bit OTHER_HTTP for every method that isn't
// in it. A rule that names such a method keeps the name in its
// EmbedderConditions, beside the bit.

// Whether the methods that `condition` names are in lower case. Firefox
// refuses others, which would never match.
bool HasLowercaseMethods(
    const api::declarative_net_request::RuleCondition& condition);

// Whether `rules`, which a Chrome extension's call adds, name only methods of
// Chromium's list. Its bindings refuse others, but the call comes from a
// process that the browser doesn't trust.
bool HasOnlyChromiumMethods(
    const std::vector<api::declarative_net_request::Rule>& rules);

// Why a static rule with `condition` is invalid for the methods it names, if it
// is: those of a Chrome extension have to be in Chromium's list.
std::optional<std::u16string> StaticRuleMethodsError(
    const api::declarative_net_request::RuleCondition& condition,
    bool firefox_add_on);

// Whether the methods that `conditions` names let the rule match a request.
// `other_method` is the request's method if it is an OTHER_HTTP one; the bits
// have decided about every other.
bool DoesOtherMethodMatch(const flat::EmbedderConditions& conditions,
                          std::optional<std::string_view> other_method);

}  // namespace extensions::declarative_net_request

#endif  // EXTENSIONS_BROWSER_API_DECLARATIVE_NET_REQUEST_FIREFOX_REQUEST_METHODS_H_
