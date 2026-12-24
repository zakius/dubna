// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_COMMON_FIREFOX_CSP_H_
#define EXTENSIONS_COMMON_FIREFOX_CSP_H_

#include <string>
#include <string_view>

namespace base {
class Value;
}

namespace extensions {

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): Firefox's Content
// Security Policy of an add-on's pages, where Chromium's would refuse the
// add-on or its WebAssembly.

// `csp`, the manifest's `key` of a Firefox add-on in Manifest V3, or null when
// it is a policy that Chromium refuses: a syntax slip, or code from elsewhere.
// Firefox warns of such a policy and takes its default one, as Chromium does
// for null. Any other extension's `csp` stays as it is.
const base::Value* AcceptedFirefoxCSP(Extension& extension,
                                      std::string_view key,
                                      const base::Value* csp);

// Lets `csp`, the policy of `extension`'s pages, run WebAssembly if it is a
// Firefox add-on in Manifest V2. Firefox's default policy has
// 'wasm-unsafe-eval' and Chromium's doesn't, and Firefox runs WebAssembly in
// Manifest V2 also where the add-on's own policy leaves it out
// (nsScriptSecurityManager::ContentSecurityPolicyPermitsJSAction()).
void AllowFirefoxWebAssembly(const Extension& extension, std::string& csp);

// Adds upgrade-insecure-requests to `default_csp`, the policy of `extension`'s
// pages when its manifest has none, if it is a Firefox add-on in Manifest V3.
// Firefox's default policy has it there and Chromium's doesn't: http: and ws:
// requests of the pages go out as https: and wss:, but for those to localhost.
void UpgradeFirefoxInsecureRequests(const Extension& extension,
                                    std::string& default_csp);

}  // namespace extensions

#endif  // EXTENSIONS_COMMON_FIREFOX_CSP_H_
