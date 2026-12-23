// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef SERVICES_PROXY_RESOLVER_PUBLIC_CPP_FIREFOX_PROXY_OPTIONS_MOJOM_TRAITS_H_
#define SERVICES_PROXY_RESOLVER_PUBLIC_CPP_FIREFOX_PROXY_OPTIONS_MOJOM_TRAITS_H_

#include <stdint.h>

#include <string>

#include "base/component_export.h"
#include "mojo/public/cpp/bindings/struct_traits.h"
#include "net/base/firefox_proxy_options.h"
#include "services/proxy_resolver/public/mojom/proxy_resolver.mojom-shared.h"

namespace mojo {

template <>
struct COMPONENT_EXPORT(PROXY_RESOLVER_CPP)
    StructTraits<proxy_resolver::mojom::FirefoxProxyOptionsDataView,
                 net::FirefoxProxyOptions> {
  static const std::string& authorization(
      const net::FirefoxProxyOptions& options) {
    return options.authorization;
  }
  static const std::string& username(const net::FirefoxProxyOptions& options) {
    return options.username;
  }
  static const std::string& password(const net::FirefoxProxyOptions& options) {
    return options.password;
  }
  static bool socks4_remote_dns(const net::FirefoxProxyOptions& options) {
    return options.socks4_remote_dns;
  }
  static bool socks5_local_dns(const net::FirefoxProxyOptions& options) {
    return options.socks5_local_dns;
  }
  static const std::string& isolation_key(
      const net::FirefoxProxyOptions& options) {
    return options.isolation_key;
  }
  static uint32_t failover_seconds(const net::FirefoxProxyOptions& options) {
    return options.failover_seconds;
  }

  static bool Read(proxy_resolver::mojom::FirefoxProxyOptionsDataView data,
                   net::FirefoxProxyOptions* out);
};

}  // namespace mojo

#endif  // SERVICES_PROXY_RESOLVER_PUBLIC_CPP_FIREFOX_PROXY_OPTIONS_MOJOM_TRAITS_H_
