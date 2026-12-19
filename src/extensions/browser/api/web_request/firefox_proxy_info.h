// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_API_WEB_REQUEST_FIREFOX_PROXY_INFO_H_
#define EXTENSIONS_BROWSER_API_WEB_REQUEST_FIREFOX_PROXY_INFO_H_

#include "base/values.h"
#include "extensions/common/extension_id.h"
#include "services/network/public/mojom/url_response_head.mojom-forward.h"

namespace net {
class AuthChallengeInfo;
class ProxyChain;
}  // namespace net

// Firefox add-ons (dubna's webextensions/README.md): proxyInfo in the details
// of webRequest's events, the proxy that a request went through.
//
// The network service picks the proxy after onBeforeSendHeaders, and tells the
// browser with the response or with the proxy's login challenge. The events
// before that have no proxyInfo, where Firefox's have one. Nor has
// onHeadersReceived while any extension listens with extraHeaders: it then
// comes from network.mojom.TrustedHeaderClient, which doesn't name the proxy.
// A response from the cache has none either, nor has a WebSocket without a
// proxy login, whose handshake response doesn't name the proxy.
namespace extensions {

class PermissionHelper;
struct WebRequestInfo;

// Keeps the proxy of `response`, if it names one, for the events to come.
void SetFirefoxProxy(const network::mojom::URLResponseHead& response,
                     WebRequestInfo& request);

// Keeps the proxy that sent `challenge`, if a proxy did.
void SetFirefoxProxyFromChallenge(const net::AuthChallengeInfo& challenge,
                                  WebRequestInfo& request);

// Sets proxyInfo in `details`, those of an event for `extension_id`, if that
// is a Firefox add-on: null for a direct connection, as in Firefox, and left
// out while `proxy` is invalid, which means not known.
void AddFirefoxProxyInfo(const net::ProxyChain& proxy,
                         const PermissionHelper* permission_helper,
                         const ExtensionId& extension_id,
                         base::DictValue& details);

}  // namespace extensions

#endif  // EXTENSIONS_BROWSER_API_WEB_REQUEST_FIREFOX_PROXY_INFO_H_
