// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "services/proxy_resolver/public/cpp/firefox_proxy_options_mojom_traits.h"

namespace mojo {

// static
bool StructTraits<proxy_resolver::mojom::FirefoxProxyOptionsDataView,
                  net::FirefoxProxyOptions>::
    Read(proxy_resolver::mojom::FirefoxProxyOptionsDataView data,
         net::FirefoxProxyOptions* out) {
  out->socks4_remote_dns = data.socks4_remote_dns();
  out->socks5_local_dns = data.socks5_local_dns();
  out->failover_seconds = data.failover_seconds();
  return data.ReadAuthorization(&out->authorization) &&
         data.ReadUsername(&out->username) &&
         data.ReadPassword(&out->password) &&
         data.ReadIsolationKey(&out->isolation_key);
}

}  // namespace mojo
