// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/api/web_request/firefox_proxy_info.h"

#include "extensions/browser/api/web_request/permission_helper.h"
#include "extensions/browser/api/web_request/web_request_info.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/common/extension.h"
#include "extensions/common/extension_set.h"
#include "extensions/common/firefox_add_on.h"
#include "net/base/auth.h"
#include "net/base/proxy_chain.h"
#include "net/base/proxy_server.h"
#include "services/network/public/mojom/url_response_head.mojom.h"
#include "url/url_constants.h"

namespace extensions {

namespace {

// Firefox's name for the type of `proxy`.
const char* ProxyType(const net::ProxyServer& proxy) {
  switch (proxy.scheme()) {
    case net::ProxyServer::SCHEME_HTTP:
      return "http";
    case net::ProxyServer::SCHEME_SOCKS4:
      return "socks4";
    case net::ProxyServer::SCHEME_SOCKS5:
      return "socks";
    default:
      // SCHEME_HTTPS, and SCHEME_QUIC, an HTTPS proxy reached over QUIC.
      return "https";
  }
}

}  // namespace

void SetFirefoxProxy(const network::mojom::URLResponseHead& response,
                     WebRequestInfo& request) {
  // A response from the cache names the proxy that it once came through, also
  // after this request checked with the server that it is still fresh.
  if (response.was_fetched_via_cache) {
    return;
  }
  if (response.proxy_chain.IsValid()) {
    request.firefox_proxy = response.proxy_chain;
  }
}

void SetFirefoxProxyFromChallenge(const net::AuthChallengeInfo& challenge,
                                  WebRequestInfo& request) {
  if (!challenge.is_proxy) {
    return;
  }
  // Only HTTP and HTTPS proxies send one.
  const auto scheme = challenge.challenger.scheme() == url::kHttpsScheme
                          ? net::ProxyServer::SCHEME_HTTPS
                          : net::ProxyServer::SCHEME_HTTP;
  request.firefox_proxy = net::ProxyChain::FromSchemeHostAndPort(
      scheme, challenge.challenger.host(), challenge.challenger.port());
}

void AddFirefoxProxyInfo(const net::ProxyChain& proxy,
                         const PermissionHelper* permission_helper,
                         const ExtensionId& extension_id,
                         base::DictValue& details) {
  if (!proxy.IsValid()) {
    return;
  }
  const Extension* extension =
      permission_helper->extension_registry()->enabled_extensions().GetByID(
          extension_id);
  if (!extension || !IsFirefoxAddOn(*extension)) {
    return;
  }
  if (proxy.is_direct()) {
    details.Set("proxyInfo", base::Value());
    return;
  }
  // Firefox also gives failoverTimeout, proxyAuthorizationHeader and
  // connectionIsolationKey. The ProxyChain has no timeout, and the other two
  // are the login of the add-on that chose the proxy, which every add-on that
  // sees the request would get.
  const net::ProxyServer& server = proxy.First();
  details.Set(
      "proxyInfo",
      base::DictValue()
          .Set("host", server.host_port_pair().host())
          .Set("port", static_cast<int>(server.GetPort()))
          .Set("type", ProxyType(server))
          // Firefox's value for none: the username of a proxy.onRequest answer
          // isn't used (ReadProxy() in proxy_internal_api.cc).
          .Set("username", "")
          // Whether the proxy looks up the host, which Chromium leaves to
          // every SOCKS 5 proxy and to no SOCKS 4 one. False for an HTTP
          // proxy, as in Firefox.
          .Set("proxyDNS",
               server.scheme() == net::ProxyServer::SCHEME_SOCKS5));
}

}  // namespace extensions
