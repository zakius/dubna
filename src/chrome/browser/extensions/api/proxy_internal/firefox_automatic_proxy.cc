// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/proxy_internal/firefox_automatic_proxy.h"

#include <stdint.h>

#include <memory>
#include <optional>
#include <utility>

#include "base/memory/ref_counted.h"
#include "content/public/browser/network_service_instance.h"
#include "mojo/public/cpp/bindings/pending_remote.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "mojo/public/cpp/bindings/self_owned_receiver.h"
#include "net/base/network_anonymization_key.h"
#include "net/proxy_resolution/proxy_info.h"
#include "services/network/public/mojom/network_context.mojom.h"
#include "services/network/public/mojom/proxy_lookup_client.mojom.h"
#include "url/gurl.h"

namespace extensions::firefox_proxy {

// A network context with one configuration. Its lookups keep it, so that they
// end by that configuration when a new one comes.
class AutomaticProxy::Context : public base::RefCounted<Context> {
 public:
  explicit Context(network::mojom::NetworkContextParamsPtr params) {
    content::CreateNetworkContextInNetworkService(
        remote_.BindNewPipeAndPassReceiver(), std::move(params));
  }

  network::mojom::NetworkContext& get() { return *remote_; }

  // False once the network service has crashed.
  bool IsConnected() const { return remote_.is_connected(); }

 private:
  friend class base::RefCounted<Context>;
  ~Context() = default;

  mojo::Remote<network::mojom::NetworkContext> remote_;
};

namespace {

// Answers one lookup, without proxies if the network service goes away first.
class Lookup : public network::mojom::ProxyLookupClient {
 public:
  explicit Lookup(AutomaticProxy::Callback callback)
      : callback_(std::move(callback)) {}

  ~Lookup() override {
    if (callback_) {
      std::move(callback_).Run(net::ProxyInfo());
    }
  }

  // network::mojom::ProxyLookupClient:
  void OnProxyLookupComplete(
      int32_t net_error,
      const std::optional<net::ProxyInfo>& proxy_info) override {
    if (callback_) {
      std::move(callback_).Run(proxy_info.value_or(net::ProxyInfo()));
    }
  }

 private:
  AutomaticProxy::Callback callback_;
};

}  // namespace

AutomaticProxy::AutomaticProxy(CreateParams create_params)
    : create_params_(std::move(create_params)) {}

AutomaticProxy::~AutomaticProxy() = default;

void AutomaticProxy::Find(const GURL& url,
                          const net::ProxyConfigWithAnnotation& config,
                          Callback callback) {
  if (!context_ || !context_->IsConnected() ||
      !config.value().Equals(config_.value())) {
    config_ = config;
    network::mojom::NetworkContextParamsPtr params = create_params_.Run();
    params->initial_proxy_config = config;
    context_ = base::MakeRefCounted<Context>(std::move(params));
  }
  mojo::PendingRemote<network::mojom::ProxyLookupClient> client;
  mojo::MakeSelfOwnedReceiver(
      std::make_unique<Lookup>(base::BindOnce(
          [](scoped_refptr<Context> context, Callback callback,
             const net::ProxyInfo& info) { std::move(callback).Run(info); },
          context_, std::move(callback))),
      client.InitWithNewPipeAndPassReceiver());
  context_->get().LookUpProxyForURL(url, net::NetworkAnonymizationKey(),
                                    std::move(client));
}

}  // namespace extensions::firefox_proxy
