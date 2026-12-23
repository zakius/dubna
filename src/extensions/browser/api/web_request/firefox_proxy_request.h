// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_API_WEB_REQUEST_FIREFOX_PROXY_REQUEST_H_
#define EXTENSIONS_BROWSER_API_WEB_REQUEST_FIREFOX_PROXY_REQUEST_H_

#include <stdint.h>

#include <string>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/values.h"
#include "extensions/common/constants.h"
#include "net/base/proxy_chain.h"
#include "net/proxy_resolution/proxy_list.h"

class GURL;

namespace content {
class BrowserContext;
}

// Firefox add-ons (dubna's webextensions/README.md): the details of
// proxy.onRequest. The network service resolves a request's proxy, and names
// the request with a key (net/base/firefox_proxy_request.h). The browser finds
// the request by that key among those that the webRequest proxies follow. They
// follow every page's requests while an enabled add-on has the webRequest or,
// for a Firefox add-on, the proxy permission.
//
// Firefox resolves a request's proxy before the webRequest events, whose
// details name it (firefox_proxy_info.h); the network service does it after
// onBeforeSendHeaders. So the webRequest proxies first find a request's
// proxies here, and the network service's question for them gets the same
// answer.
namespace extensions {

class Extension;
struct WebRequestInfo;

// The proxy settings of a profile, which know the proxies of its requests
// (firefox_proxy_config.h).
class FirefoxProxySource {
 public:
  using Callback = base::OnceCallback<void(const net::ProxyList&)>;

  // Runs `callback`, at once or later, with the proxies of the request to
  // `url` that `key` names, made in the cookie store `cookie_store_id`, or
  // with an empty list when only the network service can tell.
  virtual void FindProxies(const GURL& url,
                           uint64_t key,
                           const std::string& cookie_store_id,
                           Callback callback) = 0;

 protected:
  virtual ~FirefoxProxySource() = default;
};

// Sets the source of `context`'s requests, or, with null, takes it away.
void SetFirefoxProxySource(content::BrowserContext* context,
                           FirefoxProxySource* source);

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
  void Add(WebRequestInfo& info, int render_process_id, int32_t request_id);

  // The same for a WebSocket's in `context`, which has no ID in the network
  // service.
  void AddWebSocket(WebRequestInfo& info, content::BrowserContext* context);

  // Finds the request's proxies before its first webRequest event, if a
  // Firefox add-on may see that event. Returns false if the events can go on.
  // Otherwise add-ons are being asked, and `resume` runs after their answer.
  // Does nothing when called again.
  bool FindProxies(content::BrowserContext* context, base::OnceClosure resume);

  // The proxies found for a request in the cookie store `cookie_store_id`, or
  // null.
  const net::ProxyList* proxies(const std::string& cookie_store_id) const;

  // `proxy`, which the network service names, with the options that its add-on
  // gave it (net/base/firefox_proxy_options.h). Their number in `proxy` itself
  // is the network service's, which means nothing here. Of two proxies that
  // differ only in their options, it is the first.
  net::ProxyChain WithOptions(const net::ProxyChain& proxy) const;

 private:
  void OnProxies(content::BrowserContext* context,
                 const net::ProxyList& proxies);

  raw_ptr<WebRequestInfo> info_ = nullptr;
  uint64_t key_ = 0;
  // The cookie store that the proxies were asked for, empty before.
  std::string cookie_store_id_;
  bool answered_ = false;
  // Empty while they aren't known.
  net::ProxyList proxies_;
  base::OnceClosure resume_;
  base::WeakPtrFactory<FirefoxProxyRequestEntry> weak_factory_{this};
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
// key it is the last WebSocket of `context` to `url` that hasn't connected yet,
// if there is one: of two that a page opens to one host at the same time, both
// get the details of the last.
FirefoxProxyRequest GetFirefoxProxyRequest(content::BrowserContext* context,
                                           uint64_t key,
                                           const GURL& url);

// The proxies already found for that request, or null. Null too if they were
// asked for another cookie store than the one it turns out to be in: an add-on
// may have picked them by it.
const net::ProxyList* GetFirefoxProxies(content::BrowserContext* context,
                                        uint64_t key,
                                        const GURL& url,
                                        const std::string& cookie_store_id);

// Whether the webRequest proxies have to follow the requests for `extension`,
// a Firefox add-on that may listen to proxy.onRequest.
bool NeedsFirefoxProxyRequests(const Extension& extension);

}  // namespace extensions

#endif  // EXTENSIONS_BROWSER_API_WEB_REQUEST_FIREFOX_PROXY_REQUEST_H_
