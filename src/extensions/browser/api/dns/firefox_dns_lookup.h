// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_API_DNS_FIREFOX_DNS_LOOKUP_H_
#define EXTENSIONS_BROWSER_API_DNS_FIREFOX_DNS_LOOKUP_H_

#include <string>
#include <vector>

#include "base/functional/callback_forward.h"
#include "base/types/expected.h"
#include "extensions/common/api/dns.h"

namespace content {
class BrowserContext;
}

namespace extensions {

class Extension;

// The record, or Firefox's name for the error ("NS_ERROR_UNKNOWN_HOST").
using FirefoxDnsCallback =
    base::OnceCallback<void(base::expected<api::dns::DNSRecord, std::string>)>;

// Firefox's dns.resolve(hostname, flags), for a Firefox add-on
// (IsFirefoxAddOn). The dns.resolve() of the bundled uBlock Origin asks for the
// request's URL, to look up only what the request's proxy leaves to this
// computer. As in Firefox, an add-on's lookup has no request: it fails while
// the browser's own proxy setting is a SOCKS 5 proxy, which looks up the names
// itself, and an add-on that follows each request's proxy reads webRequest's
// proxyInfo.
void ResolveForFirefoxAddOn(const Extension& add_on,
                            content::BrowserContext& context,
                            const std::string& hostname,
                            const std::vector<api::dns::ResolveFlag>& flags,
                            FirefoxDnsCallback callback);

}  // namespace extensions

#endif  // EXTENSIONS_BROWSER_API_DNS_FIREFOX_DNS_LOOKUP_H_
