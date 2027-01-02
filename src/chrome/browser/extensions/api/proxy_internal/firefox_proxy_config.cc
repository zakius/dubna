// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/proxy_internal/firefox_proxy_config.h"

#include <stdint.h>

#include <map>
#include <optional>
#include <utility>

#include "base/base64.h"
#include "base/callback_list.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/observer_list.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/unguessable_token.h"
#include "chrome/browser/extensions/api/proxy_internal/proxy_internal_api.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/containers_partition.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/storage_partition_config.h"
#include "extensions/browser/api/web_request/firefox_proxy_request.h"
#include "extensions/common/firefox_cookie_store.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "mojo/public/cpp/bindings/self_owned_receiver.h"
#include "net/base/net_errors.h"
#include "net/proxy_resolution/proxy_config.h"
#include "net/proxy_resolution/proxy_config_service.h"
#include "net/proxy_resolution/proxy_config_with_annotation.h"
#include "net/proxy_resolution/proxy_host_matching_rules.h"
#include "net/proxy_resolution/proxy_info.h"
#include "net/proxy_resolution/proxy_list.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/proxy_resolver/public/mojom/proxy_resolver.mojom.h"
#include "url/gurl.h"

namespace extensions::firefox_proxy {

namespace {

// The script's first line, then the wrapper's token.
constexpr char kScriptStart[] = "// Firefox add-ons: proxy.onRequest ";

constexpr net::NetworkTrafficAnnotationTag kTrafficAnnotation =
    net::DefineNetworkTrafficAnnotation("firefox_add_ons_proxy", R"(
      semantics {
        sender: "Firefox add-ons"
        description:
          "Proxy settings that ask a Firefox add-on, through Firefox's "
          "proxy.onRequest, which proxy each request goes through."
        trigger: "An installed add-on listens to proxy.onRequest."
        data: "None: these are settings, not a request."
        destination: OTHER
      }
      policy {
        cookies_allowed: NO
        setting: "Remove or disable the add-on."
        policy_exception_justification: "Not implemented."
      })");

class ConfigService;

// The wrappers by their token. On the UI thread, as the wrappers and the
// resolver factory are.
std::map<std::string, base::WeakPtr<ConfigService>>& Wrappers() {
  static base::NoDestructor<std::map<std::string, base::WeakPtr<ConfigService>>>
      wrappers;
  return *wrappers;
}

class ConfigService : public net::ProxyConfigService,
                      public net::ProxyConfigService::Observer,
                      public FirefoxProxySource {
 public:
  ConfigService(content::BrowserContext* context,
                std::unique_ptr<net::ProxyConfigService> inner,
                AutomaticProxy::CreateParams create_params)
      : context_(context),
        inner_(std::move(inner)),
        automatic_proxy_(std::move(create_params)),
        token_(base::UnguessableToken::Create().ToString()) {
    Wrappers()[token_] = weak_factory_.GetWeakPtr();
    inner_->AddObserver(this);
    SetFirefoxProxySource(context, this);
    if (FirefoxProxyRequests* requests = FirefoxProxyRequests::Get(context)) {
      listening_ = requests->Listening(context);
      subscription_ = requests->OnListeningChanged(base::BindRepeating(
          &ConfigService::OnListeningChanged, base::Unretained(this)));
    }
  }

  ConfigService(const ConfigService&) = delete;
  ConfigService& operator=(const ConfigService&) = delete;

  ~ConfigService() override {
    SetFirefoxProxySource(context_, nullptr);
    inner_->RemoveObserver(this);
    Wrappers().erase(token_);
  }

  // net::ProxyConfigService:
  void AddObserver(Observer* observer) override {
    observers_.AddObserver(observer);
  }
  void RemoveObserver(Observer* observer) override {
    observers_.RemoveObserver(observer);
  }
  ConfigAvailability GetLatestProxyConfig(
      net::ProxyConfigWithAnnotation* config) override {
    if (!listening_) {
      return inner_->GetLatestProxyConfig(config);
    }
    std::string script =
        base::StrCat({kScriptStart, token_,
                      "\nfunction FindProxyForURL(url, host) {\n"
                      "  return 'DIRECT';\n}\n"});
    *config = net::ProxyConfigWithAnnotation(
        net::ProxyConfig::CreateFromCustomPacURL(
            GURL(base::StrCat({"data:application/x-ns-proxy-autoconfig;base64,",
                               base::Base64Encode(script)}))),
        kTrafficAnnotation);
    return CONFIG_VALID;
  }
  void OnLazyPoll() override { inner_->OnLazyPoll(); }
  bool UsesPolling() override { return inner_->UsesPolling(); }

  // net::ProxyConfigService::Observer:
  void OnProxyConfigChanged(const net::ProxyConfigWithAnnotation& config,
                            ConfigAvailability availability) override {
    if (!listening_) {
      for (Observer& observer : observers_) {
        observer.OnProxyConfigChanged(config, availability);
      }
    }
  }

  // FirefoxProxySource:
  void FindProxies(const GURL& url,
                   uint64_t key,
                   const std::string& cookie_store_id,
                   Callback callback) override {
    // The network service never asks a PAC script, such as the wrapper's,
    // about localhost and the like.
    if (net::ProxyHostMatchingRules::MatchesImplicitRules(url)) {
      std::move(callback).Run(Direct());
      return;
    }
    if (listening_) {
      Ask(url, key, cookie_store_id, std::move(callback));
      return;
    }
    net::ProxyConfigWithAnnotation config;
    if (inner_->GetLatestProxyConfig(&config) == CONFIG_PENDING) {
      std::move(callback).Run(net::ProxyList());
      return;
    }
    auto answer = base::BindOnce(
        [](Callback callback, const net::ProxyInfo& own) {
          std::move(callback).Run(own.proxy_list());
        },
        std::move(callback));
    if (config.value().HasAutomaticSettings()) {
      // The profile's network context has the same settings now, and has
      // loaded its script or looked for one already.
      LookUpProxy(*context_->GetDefaultStoragePartition()->GetNetworkContext(),
                  url, std::move(answer));
      return;
    }
    FindOwn(url, std::move(answer));
  }

  // Answers the network service, with the proxies that the request had in its
  // webRequest events if it had some: Firefox asks the add-ons once for each
  // request.
  void Resolve(const GURL& url,
               uint64_t key,
               const base::FilePath& partition_path,
               base::OnceCallback<void(const net::ProxyInfo&)> callback) {
    auto answer = base::BindOnce(&ConfigService::OnAnswer, std::move(callback));
    const std::string cookie_store_id = CookieStoreId(partition_path);
    if (const net::ProxyList* found =
            GetFirefoxProxies(context_, key, url, cookie_store_id)) {
      std::move(answer).Run(*found);
      return;
    }
    Ask(url, key, cookie_store_id, std::move(answer));
  }

 private:
  static net::ProxyList Direct() {
    net::ProxyList direct;
    direct.AddProxyChain(net::ProxyChain::Direct());
    return direct;
  }

  // Asks the add-ons for the proxies of a request to `url`, named by `key`
  // (net/base/firefox_proxy_request.h), in the cookie store
  // `cookie_store_id`, building on the browser's own. As in Firefox, a host on
  // the browser's proxy exceptions goes direct whatever they answer; they are
  // still asked, as Firefox asks them before it checks the exceptions. Where
  // Firefox waits for their answer, such a request doesn't, since the answer
  // changes nothing.
  void Ask(const GURL& url,
           uint64_t key,
           const std::string& cookie_store_id,
           Callback callback) {
    FindOwn(url, base::BindOnce(&ConfigService::AskWithOwn,
                                weak_factory_.GetWeakPtr(), url, key,
                                cookie_store_id, std::move(callback)));
  }

  void AskWithOwn(const GURL& url,
                  uint64_t key,
                  const std::string& cookie_store_id,
                  Callback callback,
                  const net::ProxyInfo& own) {
    FirefoxProxyRequests* requests = FirefoxProxyRequests::Get(context_);
    if (!requests) {
      std::move(callback).Run(own.proxy_list());
      return;
    }
    FirefoxProxyRequests::Resolution resolution;
    resolution.url = url;
    resolution.key = key;
    resolution.cookie_store_id = cookie_store_id;
    resolution.own = own.proxy_list();
    if (own.did_bypass_proxy()) {
      std::move(callback).Run(own.proxy_list());
      requests->Ask(context_, std::move(resolution), base::DoNothing());
      return;
    }
    requests->Ask(context_, std::move(resolution), std::move(callback));
  }

  static void OnAnswer(base::OnceCallback<void(const net::ProxyInfo&)> callback,
                       const net::ProxyList& proxies) {
    net::ProxyInfo info;
    info.UseProxyList(proxies);
    std::move(callback).Run(info);
  }

  // Firefox's cookieStoreId of the storage partition at `partition_path`, a
  // container's or another. The path has only a hash of the container's ID, so
  // the partition itself tells it, which is loaded while it makes requests.
  std::string CookieStoreId(const base::FilePath& partition_path) {
    if (context_->IsOffTheRecord()) {
      return kFirefoxPrivateCookieStore;
    }
    std::string id = kFirefoxDefaultCookieStore;
    context_->ForEachLoadedStoragePartition(
        [&](content::StoragePartition* partition) {
          const content::StoragePartitionConfig& config =
              partition->GetConfig();
          if (content::IsContainersPartition(config) &&
              partition->GetPath() == partition_path) {
            id = FirefoxContainerStoreId(config.partition_name());
          }
        });
    return id;
  }

  // Runs `callback` with the browser's own proxies for `url`, or direct: at
  // once when they are fixed. Otherwise this service, and so its context, may
  // be gone by then.
  void FindOwn(const GURL& url, ProxyCallback callback) {
    net::ProxyInfo info;
    info.UseDirect();
    net::ProxyConfigWithAnnotation config;
    if (inner_->GetLatestProxyConfig(&config) == CONFIG_VALID) {
      if (config.value().HasAutomaticSettings()) {
        automatic_proxy_.Find(url, config, std::move(callback));
        return;
      }
      config.value().proxy_rules().Apply(url, &info);
    }
    std::move(callback).Run(info);
  }

  void OnListeningChanged() {
    FirefoxProxyRequests* requests = FirefoxProxyRequests::Get(context_);
    bool listening = requests && requests->Listening(context_);
    if (listening == listening_) {
      return;
    }
    listening_ = listening;
    net::ProxyConfigWithAnnotation config;
    ConfigAvailability availability = GetLatestProxyConfig(&config);
    if (availability == CONFIG_PENDING) {
      return;
    }
    for (Observer& observer : observers_) {
      observer.OnProxyConfigChanged(config, availability);
    }
  }

  raw_ptr<content::BrowserContext> context_;
  std::unique_ptr<net::ProxyConfigService> inner_;
  AutomaticProxy automatic_proxy_;
  const std::string token_;
  bool listening_ = false;
  base::ObserverList<Observer>::Unchecked observers_;
  base::CallbackListSubscription subscription_;
  base::WeakPtrFactory<ConfigService> weak_factory_{this};
};

class Resolver : public proxy_resolver::mojom::ProxyResolver {
 public:
  Resolver(base::WeakPtr<ConfigService> service,
           const base::FilePath& partition_path,
           mojo::PendingRemote<
               proxy_resolver::mojom::ProxyResolverFactoryRequestClient>
               factory_client)
      : service_(std::move(service)),
        partition_path_(partition_path),
        factory_client_(std::move(factory_client)) {
    factory_client_->ReportResult(net::OK);
  }

  // proxy_resolver::mojom::ProxyResolver:
  void GetProxyForUrl(
      const GURL& url,
      mojo::PendingRemote<proxy_resolver::mojom::ProxyResolverRequestClient>
          client,
      uint64_t firefox_proxy_request) override {
    auto report = base::BindOnce(
        [](mojo::Remote<proxy_resolver::mojom::ProxyResolverRequestClient>
               client,
           const net::ProxyInfo& info) { client->ReportResult(net::OK, info); },
        mojo::Remote<proxy_resolver::mojom::ProxyResolverRequestClient>(
            std::move(client)));
    if (!service_) {
      net::ProxyInfo direct;
      direct.UseDirect();
      std::move(report).Run(direct);
      return;
    }
    service_->Resolve(url, firefox_proxy_request, partition_path_,
                      std::move(report));
  }

 private:
  base::WeakPtr<ConfigService> service_;
  // Of the network context's storage partition, or empty.
  const base::FilePath partition_path_;
  mojo::Remote<proxy_resolver::mojom::ProxyResolverFactoryRequestClient>
      factory_client_;
};

// A resolver for the wrapper's script, for a network context of the storage
// partition at `partition_path`.
void CreatePartitionResolver(
    const std::string& pac_script,
    const base::FilePath& partition_path,
    mojo::PendingReceiver<proxy_resolver::mojom::ProxyResolver> receiver,
    mojo::PendingRemote<
        proxy_resolver::mojom::ProxyResolverFactoryRequestClient> client) {
  std::string_view rest = std::string_view(pac_script)
                              .substr(std::string_view(kScriptStart).size());
  std::string token(rest.substr(0, rest.find('\n')));
  auto it = Wrappers().find(token);
  base::WeakPtr<ConfigService> service;
  if (it != Wrappers().end()) {
    service = it->second;
  }
  mojo::MakeSelfOwnedReceiver(
      std::make_unique<Resolver>(std::move(service), partition_path,
                                 std::move(client)),
      std::move(receiver));
}

// The resolver factory of one storage partition's network context.
class PartitionResolverFactory
    : public proxy_resolver::mojom::ProxyResolverFactory {
 public:
  PartitionResolverFactory(
      const base::FilePath& partition_path,
      mojo::PendingRemote<proxy_resolver::mojom::ProxyResolverFactory> inner)
      : partition_path_(partition_path), inner_(std::move(inner)) {}

  // proxy_resolver::mojom::ProxyResolverFactory:
  void CreateResolver(
      const std::string& pac_script,
      mojo::PendingReceiver<proxy_resolver::mojom::ProxyResolver> receiver,
      mojo::PendingRemote<
          proxy_resolver::mojom::ProxyResolverFactoryRequestClient> client)
      override {
    if (IsScript(pac_script)) {
      CreatePartitionResolver(pac_script, partition_path_, std::move(receiver),
                              std::move(client));
      return;
    }
    inner_->CreateResolver(pac_script, std::move(receiver), std::move(client));
  }

 private:
  const base::FilePath partition_path_;
  mojo::Remote<proxy_resolver::mojom::ProxyResolverFactory> inner_;
};

}  // namespace

std::unique_ptr<net::ProxyConfigService> WrapConfigService(
    content::BrowserContext* context,
    std::unique_ptr<net::ProxyConfigService> config_service,
    AutomaticProxy::CreateParams create_params) {
  return std::make_unique<ConfigService>(context, std::move(config_service),
                                         std::move(create_params));
}

void WrapResolverFactory(
    content::BrowserContext* context,
    const base::FilePath& relative_partition_path,
    mojo::PendingRemote<proxy_resolver::mojom::ProxyResolverFactory>& factory) {
  if (!factory) {
    return;
  }
  mojo::PendingRemote<proxy_resolver::mojom::ProxyResolverFactory> wrapper;
  mojo::MakeSelfOwnedReceiver(
      std::make_unique<PartitionResolverFactory>(
          context->GetPath().Append(relative_partition_path),
          std::move(factory)),
      wrapper.InitWithNewPipeAndPassReceiver());
  factory = std::move(wrapper);
}

bool IsScript(const std::string& pac_script) {
  return base::StartsWith(pac_script, kScriptStart);
}

void CreateResolver(
    const std::string& pac_script,
    mojo::PendingReceiver<proxy_resolver::mojom::ProxyResolver> receiver,
    mojo::PendingRemote<
        proxy_resolver::mojom::ProxyResolverFactoryRequestClient> client) {
  CreatePartitionResolver(pac_script, base::FilePath(), std::move(receiver),
                          std::move(client));
}

}  // namespace extensions::firefox_proxy
