// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef NET_BASE_FIREFOX_PROXY_AUTHORIZATION_H_
#define NET_BASE_FIREFOX_PROXY_AUTHORIZATION_H_

#include "net/base/proxy_chain.h"

// Firefox add-ons (dubna's webextensions/README.md): the
// proxyAuthorizationHeader of a proxy that an add-on's proxy.onRequest answers
// with (firefox_proxy_options.h), sent to that proxy as Proxy-Authorization.
namespace net {

class HttpRequestHeaders;

// Sets Proxy-Authorization in `headers`, those of a request to the proxy of
// `chain`, if it has one. Called before the HTTP auth controller adds its own:
// as in Firefox, the credentials that answered the proxy's 407 win.
void AddFirefoxProxyAuthorization(const ProxyChain& chain,
                                  HttpRequestHeaders* headers);

}  // namespace net

#endif  // NET_BASE_FIREFOX_PROXY_AUTHORIZATION_H_
