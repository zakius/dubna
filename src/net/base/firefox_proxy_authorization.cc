// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "net/base/firefox_proxy_authorization.h"

#include <utility>

#include "net/base/firefox_proxy_options.h"
#include "net/http/http_request_headers.h"

namespace net {

void AddFirefoxProxyAuthorization(const ProxyChain& chain,
                                  HttpRequestHeaders* headers) {
  FirefoxProxyOptions options = GetFirefoxProxyOptions(chain);
  if (!options.authorization.empty()) {
    headers->SetHeader(HttpRequestHeaders::kProxyAuthorization,
                       std::move(options.authorization));
  }
}

}  // namespace net
