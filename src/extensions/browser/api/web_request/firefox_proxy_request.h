// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_API_WEB_REQUEST_FIREFOX_PROXY_REQUEST_H_
#define EXTENSIONS_BROWSER_API_WEB_REQUEST_FIREFOX_PROXY_REQUEST_H_

#include <stdint.h>

#include "base/memory/raw_ptr.h"
#include "base/values.h"
#include "extensions/common/constants.h"

class GURL;

// Firefox add-ons (dubna's webextensions/README.md): the details of
// proxy.onRequest. The network service resolves a request's proxy, and names
// the request with a key (net/base/firefox_proxy_request.h). The browser finds
// the request by that key among those that the webRequest proxies follow. They
// follow every page's requests while an enabled add-on has the webRequest or,
// for a Firefox add-on, the proxy permission.
namespace extensions {

class Extension;
struct WebRequestInfo;

// Makes the WebRequestInfo it is a member of known to
// GetFirefoxProxyRequest() until it is destroyed. On the UI thread, as the
// webRequest proxies are.
class FirefoxProxyRequestEntry {
 public:
  FirefoxProxyRequestEntry();
  FirefoxProxyRequestEntry(const FirefoxProxyRequestEntry&) = delete;
  FirefoxProxyRequestEntry& operator=(const FirefoxProxyRequestEntry&) = delete;
  ~FirefoxProxyRequestEntry();

  // `info` is the one this is a member of, made by the process
  // `render_process_id` and with the ID `request_id` in the network service.
  void Add(const WebRequestInfo& info,
           int render_process_id,
           int32_t request_id);

  // The same for a WebSocket's, which has no ID in the network service.
  void AddWebSocket(const WebRequestInfo& info);

 private:
  raw_ptr<const WebRequestInfo> info_ = nullptr;
  uint64_t key_ = 0;
};

// A request as proxy.onRequest and its filters see it.
struct FirefoxProxyRequest {
  // Firefox's details, but for incognito and cookieStoreId, which the caller
  // knows. A request that isn't known has no requestId.
  base::DictValue details;
  // For the filter's windowId. The details don't have it, as in Firefox.
  int window_id = extension_misc::kUnknownWindowId;
};

// The request that `key` names, whose proxy is resolved for `url`. Without a
// key it is the last WebSocket to `url` that hasn't connected yet, if there is
// one: of two that a page opens to one host at the same time, both get the
// details of the last.
FirefoxProxyRequest GetFirefoxProxyRequest(uint64_t key, const GURL& url);

// Whether the webRequest proxies have to follow the requests for `extension`,
// a Firefox add-on that may listen to proxy.onRequest.
bool NeedsFirefoxProxyRequests(const Extension& extension);

}  // namespace extensions

#endif  // EXTENSIONS_BROWSER_API_WEB_REQUEST_FIREFOX_PROXY_REQUEST_H_
