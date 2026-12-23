// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/api/web_request/firefox_proxy_info.h"

#include <utility>

#include "extensions/browser/api/web_request/permission_helper.h"
#include "extensions/browser/api/web_request/web_request_info.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/common/extension.h"
#include "extensions/common/extension_set.h"
#include "extensions/common/firefox_add_on.h"
#include "net/base/auth.h"
#include "net/base/firefox_proxy_options.h"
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
    request.firefox_proxy =
        request.firefox_proxy_request.WithOptions(response.proxy_chain);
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
  request.firefox_proxy = request.firefox_proxy_request.WithOptions(
      net::ProxyChain::FromSchemeHostAndPort(
          scheme, challenge.challenger.host(), challenge.challenger.port()));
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
  const net::ProxyServer& server = proxy.First();
  const net::FirefoxProxyOptions options = net::GetFirefoxProxyOptions(proxy);
  // Firefox gives the login of the add-on that chose the proxy to every add-on
  // that sees the request. Here only that add-on gets it. As in Firefox, no
  // add-on gets the password.
  const bool own = options.add_on == extension_id;
  auto info = base::DictValue()
                  .Set("host", server.host_port_pair().host())
                  .Set("port", static_cast<int>(server.GetPort()))
                  .Set("type", ProxyType(server))
                  // Empty for none, as in Firefox.
                  .Set("username", own ? options.username : "")
                  // Whether the proxy looks up the host, which Chromium leaves
                  // to a SOCKS 5 proxy unless proxy.settings says otherwise.
                  // False for an HTTP proxy, as in Firefox.
                  .Set("proxyDNS",
                       (server.scheme() == net::ProxyServer::SCHEME_SOCKS5 &&
                        !options.socks5_local_dns) ||
                           options.socks4_remote_dns);
  if (own) {
    info.Set("proxyAuthorizationHeader", options.authorization);
    info.Set("connectionIsolationKey", options.isolation_key);
    info.Set("failoverTimeout", static_cast<int>(options.failover_seconds));
  }
  details.Set("proxyInfo", std::move(info));
}

}  // namespace extensions
