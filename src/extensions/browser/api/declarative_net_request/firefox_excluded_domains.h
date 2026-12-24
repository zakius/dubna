// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_API_DECLARATIVE_NET_REQUEST_FIREFOX_EXCLUDED_DOMAINS_H_
#define EXTENSIONS_BROWSER_API_DECLARATIVE_NET_REQUEST_FIREFOX_EXCLUDED_DOMAINS_H_

#include <string>
#include <vector>

namespace extensions::declarative_net_request {

// Firefox add-ons (dubna's webextensions/README.md): in Firefox a rule doesn't
// match a host that one of its excluded domains has, whatever else it lists.
// url_pattern_index lets the longest domain of the two lists decide, so
// requestDomains: ["sub.a.com"] wins over excludedRequestDomains: ["a.com"].
//
// Takes the domains that `excluded` covers out of `included`, both canonical.
// What is left means the same in both browsers. Returns false when nothing is
// left of a list that had domains: an empty one would match every host.
bool RemoveExcludedDomains(std::vector<std::string>& included,
                           const std::vector<std::string>& excluded);

}  // namespace extensions::declarative_net_request

#endif  // EXTENSIONS_BROWSER_API_DECLARATIVE_NET_REQUEST_FIREFOX_EXCLUDED_DOMAINS_H_
