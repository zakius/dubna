// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_API_WEB_REQUEST_FIREFOX_SECURITY_INFO_H_
#define EXTENSIONS_BROWSER_API_WEB_REQUEST_FIREFOX_SECURITY_INFO_H_

#include <string>

#include "base/values.h"
#include "extensions/browser/extension_function.h"
#include "extensions/common/extension_id.h"

namespace content {
class BrowserContext;
}  // namespace content

namespace extensions {

// Whether a listener of `extension_id` for `event_name` may call
// webRequest.getSecurityInfo() for the requests that it holds: a Firefox
// add-on's blocking onHeadersReceived listener. The network service sends the
// connection's net::SSLInfo to the browser while there is one, the way it does
// for Chromium's own "securityInfo" option.
bool MayAskFirefoxSecurityInfo(content::BrowserContext* context,
                               const ExtensionId& extension_id,
                               const std::string& event_name,
                               bool is_blocking);

// Firefox's webRequest.getSecurityInfo() (dubna's webextensions/README.md): the
// security of a request's connection, while blocking onHeadersReceived
// listeners hold the request. It gives undefined for any other request, and for
// one that the add-on may not see. What Chromium doesn't know is left out:
// hpkp, usedPrivateDns, and the certificate transparency of a certificate from
// the cache.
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
