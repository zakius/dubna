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
// Before the first event it is the first proxy that the add-ons or the
// browser's fixed settings give the request (firefox_proxy_request.h), as in
// Firefox. The network service then tells which one it used, with the response
// or with the proxy's login challenge; it doesn't for a response from the
// cache, for a WebSocket, or for onHeadersReceived while any extension listens
// with extraHeaders. When only the network service can tell the proxy, from
// the user's PAC script or auto-detection, the events before have no
// proxyInfo.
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
