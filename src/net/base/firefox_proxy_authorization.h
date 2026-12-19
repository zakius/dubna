// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef NET_BASE_FIREFOX_PROXY_AUTHORIZATION_H_
#define NET_BASE_FIREFOX_PROXY_AUTHORIZATION_H_

#include <string>
#include <string_view>

#include "net/base/net_export.h"
#include "net/base/proxy_chain.h"
#include "net/base/proxy_server.h"

// Firefox add-ons (dubna's webextensions/README.md): the
// proxyAuthorizationHeader of a proxy that an add-on's proxy.onRequest answers
// with (proxy_internal_api.h), sent to that proxy as Proxy-Authorization.
//
// The proxy's ProxyChain carries a number for the header as its opaque data,
// which the socket pools, HTTP/2 sessions and the list of failed proxies
// compare. So a connection opened with one header never serves a request with
// another or with none. The headers themselves stay in this process's table,
// away from the NetLog and from the renderers, which get a response's
// ProxyChain. The number means nothing in another process: mojo's
// proxy_resolver.mojom.ProxyInfo sends the header.
namespace net {

class HttpRequestHeaders;

// A chain of `proxy`, an HTTP or HTTPS one, that gets `value`, a valid header
// value that isn't empty.
NET_EXPORT ProxyChain
ProxyChainWithFirefoxAuthorization(const ProxyServer& proxy,
                                   std::string_view value);

// The header value for the proxy of `chain`, or an empty string.
NET_EXPORT std::string GetFirefoxProxyAuthorization(const ProxyChain& chain);

// Sets Proxy-Authorization in `headers`, those of a request to the proxy of
// `chain`, if it has one. Called before the HTTP auth controller adds its own:
// as in Firefox, the credentials that answered the proxy's 407 win.
void AddFirefoxProxyAuthorization(const ProxyChain& chain,
                                  HttpRequestHeaders* headers);

}  // namespace net

#endif  // NET_BASE_FIREFOX_PROXY_AUTHORIZATION_H_
