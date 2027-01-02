// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_API_WEB_REQUEST_FIREFOX_SECURITY_INFO_H_
#define EXTENSIONS_BROWSER_API_WEB_REQUEST_FIREFOX_SECURITY_INFO_H_

#include <stdint.h>

#include <string>

#include "base/values.h"
#include "extensions/browser/extension_function.h"
#include "extensions/common/extension_id.h"

namespace content {
class BrowserContext;
}  // namespace content

namespace network {
struct ResourceRequest;
namespace mojom {
class URLResponseHead;
}  // namespace mojom
}  // namespace network

namespace extensions {

struct WebRequestInfo;

// Whether a listener of `extension_id` for `event_name` may call
// webRequest.getSecurityInfo() for the requests that it holds: a Firefox
// add-on's blocking onHeadersReceived listener. While there is one, the network
// service sends the connection's net::SSLInfo with each response. Chromium's
// own "securityInfo" option uses the header client instead, which holds every
// request twice for an answer from the browser. That serves Firefox add-ons
// too while it is in use for another listener, and always for WebSockets.
bool MayAskFirefoxSecurityInfo(content::BrowserContext* context,
                               const ExtensionId& extension_id,
                               const std::string& event_name,
                               bool is_blocking);

// Moves the net::SSLInfo that came with `response` to `info`, if a listener
// may ask for it. The loader's client, which gave `request` and `options`,
// keeps it only if it would have it without the listener.
void TakeFirefoxSecurityInfo(content::BrowserContext* context,
                             const network::ResourceRequest& request,
                             uint32_t options,
                             network::mojom::URLResponseHead& response,
                             WebRequestInfo& info);

// Firefox's webRequest.getSecurityInfo() (dubna's webextensions/README.md): the
// security of a request's connection, while blocking onHeadersReceived
// listeners hold the request. It gives undefined for any other request, for one
// that no such listener of the add-on itself matches, for one that the add-on
// may not see, and for a response that asks for a login, which comes without
// its connection's security. What Chromium doesn't know is left out:
// usedPrivateDns, since the network service forgets how it found an address,
// and the certificate transparency of a certificate from the cache.
class WebRequestGetSecurityInfoFunction : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("webRequest.getSecurityInfo", UNKNOWN)

 protected:
  ~WebRequestGetSecurityInfoFunction() override = default;
  ResponseAction Run() override;

 private:
  void OnHstsKnown(base::DictValue security_info, bool is_hsts);
};

}  // namespace extensions

#endif  // EXTENSIONS_BROWSER_API_WEB_REQUEST_FIREFOX_SECURITY_INFO_H_
