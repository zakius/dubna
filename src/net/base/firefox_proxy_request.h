// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef NET_BASE_FIREFOX_PROXY_REQUEST_H_
#define NET_BASE_FIREFOX_PROXY_REQUEST_H_

#include <stdint.h>

#include <limits>

#include "base/supports_user_data.h"
#include "net/base/net_export.h"

// Firefox add-ons (dubna's webextensions/README.md): which request a proxy is
// resolved for, so that the browser can give proxy.onRequest its tab, frame
// and type (extensions/browser/api/web_request/firefox_proxy_request.h). A
// proxy resolver gets only a URL, and of an https: URL only the origin.
//
// A key names a request by the process that made it and by its ID in the
// network service, as the browser's webRequest proxies know it. The network
// service's URLLoader sets it on its URLRequest; it goes with the request's
// HttpRequestInfo to the ProxyInfo that the resolver fills, and from there in
// proxy_resolver.mojom to the browser. A PAC script never gets it.
namespace net {

// The key of a resolution for no known request: a WebSocket's, or one that the
// network service makes by itself.
inline constexpr uint64_t kNoFirefoxProxyRequest = 0;

// The key of each connection opened ahead of a request, Firefox's
// "speculative" ones. No process has this ID.
inline constexpr uint64_t kSpeculativeFirefoxProxyRequest =
    std::numeric_limits<uint64_t>::max();

// The key of the request `request_id` of the process `process_id`; one below 1
// is the browser itself, whose ID isn't the same everywhere (0 and -1).
// kNoFirefoxProxyRequest for the request ID 0, which many requests share.
NET_EXPORT uint64_t FirefoxProxyRequestKey(int32_t process_id,
                                           int32_t request_id);

// The key that a URLRequest carries.
NET_EXPORT void SetFirefoxProxyRequestKey(base::SupportsUserData& url_request,
                                          uint64_t key);
NET_EXPORT uint64_t
GetFirefoxProxyRequestKey(const base::SupportsUserData& url_request);

}  // namespace net

#endif  // NET_BASE_FIREFOX_PROXY_REQUEST_H_
