// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef NET_BASE_FIREFOX_PROXY_OPTIONS_H_
#define NET_BASE_FIREFOX_PROXY_OPTIONS_H_

#include <stddef.h>
#include <stdint.h>

#include <string>

#include "base/time/time.h"
#include "net/base/net_export.h"
#include "net/base/proxy_chain.h"
#include "net/base/proxy_server.h"
#include "net/proxy_resolution/proxy_list.h"

// Firefox add-ons (dubna's webextensions/README.md): what an add-on's
// proxy.onRequest says of a proxy (proxy_internal_api.h) besides its type, host
// and port, its login among it, and the proxyDNS of proxy.settings.
//
// The proxy's ProxyChain carries a number for the options as its opaque data,
// which the socket pools, HTTP/2 sessions and the list of failed proxies
// compare. So a connection opened with one login or isolation key never serves
// a request with another or with none. The options themselves stay in this
// process's table, away from the NetLog and from the renderers, which get a
// response's ProxyChain. The number means nothing in another process: mojo's
// proxy_resolver.mojom.ProxyInfo sends the options.
namespace net {

struct NET_EXPORT FirefoxProxyOptions {
  FirefoxProxyOptions();
  FirefoxProxyOptions(const FirefoxProxyOptions&);
  FirefoxProxyOptions(FirefoxProxyOptions&&);
  FirefoxProxyOptions& operator=(const FirefoxProxyOptions&);
  FirefoxProxyOptions& operator=(FirefoxProxyOptions&&);
  ~FirefoxProxyOptions();

  friend bool operator==(const FirefoxProxyOptions&,
                         const FirefoxProxyOptions&) = default;

  // The Proxy-Authorization header of an HTTP or HTTPS proxy.
  std::string authorization;

  // The login of a SOCKS proxy. As in Firefox, a SOCKS 5 proxy is asked for a
  // login only when there is a username, and a SOCKS 4 one gets the username
  // alone.
  std::string username;
  std::string password;

  // Whether a SOCKS 4 proxy looks up the host itself (SOCKS 4a).
  bool socks4_remote_dns = false;

  // Whether the browser looks up the host for a SOCKS 5 proxy, which
  // otherwise does it. Only proxy.settings asks for it.
  bool socks5_local_dns = false;

  // Never sent: it only keeps connections apart.
  std::string isolation_key;

  // How long the proxy is passed over once it failed, or 0 for Chromium's own
  // delay.
  uint32_t failover_seconds = 0;

  // The ID of the add-on that chose the proxy, the only one that webRequest
  // tells these options (firefox_proxy_info.h). It stays in the browser
  // process: mojo doesn't send it.
  std::string add_on;
};

// The longest username and password that SOCKS 5 can send (RFC 1929).
inline constexpr size_t kMaxFirefoxProxyLogin = 255;

// The longest header and isolation key. The table keeps them for a while, so
// an add-on mustn't fill the memory with them. Common proxies refuse a request
// with a header this long.
inline constexpr size_t kMaxFirefoxProxyText = 16 * 1024;

// Whether the options fit the kind of `proxy` and the limits above.
NET_EXPORT bool AreFirefoxProxyOptionsValid(const ProxyServer& proxy,
                                            const FirefoxProxyOptions& options);

// A chain of `proxy` with `options`, which must be valid for it.
NET_EXPORT ProxyChain
ProxyChainWithFirefoxOptions(const ProxyServer& proxy,
                             const FirefoxProxyOptions& options);

// `proxies`, where the SOCKS ones look up the host themselves if `proxy_dns`,
// and leave it to the browser if not. It is made anew for each request, since
// the table forgets what no request uses.
NET_EXPORT ProxyList WithFirefoxProxyDns(const ProxyList& proxies,
                                         bool proxy_dns);

// The options of the proxy of `chain`, or empty ones.
NET_EXPORT FirefoxProxyOptions GetFirefoxProxyOptions(const ProxyChain& chain);

// How long the failed proxy of `chain` is passed over: `delay`, Chromium's own,
// unless its options say.
base::TimeDelta GetFirefoxProxyRetryDelay(const ProxyChain& chain,
                                          base::TimeDelta delay);

}  // namespace net

#endif  // NET_BASE_FIREFOX_PROXY_OPTIONS_H_
