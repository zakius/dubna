// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_PROXY_INTERNAL_FIREFOX_AUTOMATIC_PROXY_H_
#define CHROME_BROWSER_EXTENSIONS_API_PROXY_INTERNAL_FIREFOX_AUTOMATIC_PROXY_H_

#include "base/functional/callback.h"
#include "base/memory/scoped_refptr.h"
#include "net/proxy_resolution/proxy_config_with_annotation.h"
#include "services/network/public/mojom/network_context.mojom-forward.h"

class GURL;

namespace net {
class ProxyInfo;
}

namespace extensions::firefox_proxy {

using ProxyCallback = base::OnceCallback<void(const net::ProxyInfo&)>;

// Runs `callback` later with the proxies that `context` has for `url`, or
// without any if its settings forbid a request whose PAC script fails.
void LookUpProxy(network::mojom::NetworkContext& context,
                 const GURL& url,
                 ProxyCallback callback);

// Firefox add-ons (dubna's webextensions/README.md): what a PAC script or
// auto-detection in the browser's settings says about a request while an add-on
// listens to proxy.onRequest. Only the network service runs PAC scripts, and a
// profile's own network contexts then have the script of firefox_proxy_config.h
// instead, so this asks a network context that has the browser's settings and
// does nothing else. It exists once it's needed.
class AutomaticProxy {
 public:
  using CreateParams =
      base::RepeatingCallback<network::mojom::NetworkContextParamsPtr()>;

  // `create_params` gives the browser's default parameters of a network
  // context, with a PAC resolver and without proxy settings.
  explicit AutomaticProxy(CreateParams create_params);
  AutomaticProxy(const AutomaticProxy&) = delete;
  AutomaticProxy& operator=(const AutomaticProxy&) = delete;
  ~AutomaticProxy();

  // LookUpProxy() by `config`.
  void Find(const GURL& url,
            const net::ProxyConfigWithAnnotation& config,
            ProxyCallback callback);

 private:
  class Context;

  CreateParams create_params_;
  net::ProxyConfigWithAnnotation config_;
  scoped_refptr<Context> context_;
};

}  // namespace extensions::firefox_proxy

#endif  // CHROME_BROWSER_EXTENSIONS_API_PROXY_INTERNAL_FIREFOX_AUTOMATIC_PROXY_H_
