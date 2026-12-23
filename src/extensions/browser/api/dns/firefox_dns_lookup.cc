// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/api/dns/firefox_dns_lookup.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>

#include "base/functional/callback.h"
#include "base/strings/string_util.h"
#include "base/values.h"
#include "components/prefs/pref_service.h"
#include "components/proxy_config/firefox_proxy_settings.h"
#include "components/proxy_config/proxy_config_dictionary.h"
#include "components/proxy_config/proxy_config_pref_names.h"
#include "components/user_prefs/user_prefs.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/storage_partition.h"
#include "extensions/common/extension.h"
#include "mojo/public/cpp/bindings/pending_remote.h"
#include "mojo/public/cpp/bindings/self_owned_receiver.h"
#include "net/base/address_list.h"
#include "net/base/host_port_pair.h"
#include "net/base/ip_address.h"
#include "net/base/net_errors.h"
#include "net/base/network_anonymization_key.h"
#include "net/base/proxy_chain.h"
#include "net/base/proxy_server.h"
#include "net/base/schemeful_site.h"
#include "net/dns/public/host_resolver_results.h"
#include "net/dns/public/resolve_error_info.h"
#include "net/proxy_resolution/proxy_config.h"
#include "net/proxy_resolution/proxy_list.h"
#include "services/network/public/cpp/resolve_host_client_base.h"
#include "services/network/public/mojom/host_resolver.mojom.h"
#include "services/network/public/mojom/network_context.mojom.h"

namespace extensions {

namespace {

using api::dns::ResolveFlag;
using network::mojom::ResolveHostParameters;

constexpr char kUnknownHost[] = "NS_ERROR_UNKNOWN_HOST";

// Whether the proxy that the user, an add-on's proxy.settings or a policy set
// looks up the names itself, so that a lookup here would tell this network's
// DNS server what goes through the proxy.
bool ProxyResolvesNames(content::BrowserContext& context) {
  const base::DictValue& pref = user_prefs::UserPrefs::Get(&context)->GetDict(
      proxy_config::prefs::kProxy);
  const ProxyConfigDictionary config(pref.Clone());
  std::string servers;
  if (!config.GetProxyServer(&servers)) {
    return false;
  }
  net::ProxyConfig::ProxyRules rules;
  rules.ParseFromString(servers);
  // Without an add-on's proxyDNS, a SOCKS 5 proxy gets the names and a SOCKS 4
  // proxy gets addresses.
  const std::optional<bool> proxy_dns = proxy_config::GetFirefoxProxyDns(pref);
  const auto gets_names = [&](const net::ProxyList& proxies) {
    return std::ranges::any_of(proxies.AllChains(),
                               [&](const net::ProxyChain& chain) {
                                 if (chain.is_direct()) {
                                   return false;
                                 }
                                 switch (chain.First().scheme()) {
                                   case net::ProxyServer::SCHEME_SOCKS5:
                                     return proxy_dns.value_or(true);
                                   case net::ProxyServer::SCHEME_SOCKS4:
                                     return proxy_dns.value_or(false);
                                   default:
                                     return false;
                                 }
                               });
  };
  return gets_names(rules.single_proxies) ||
         gets_names(rules.proxies_for_http) ||
         gets_names(rules.proxies_for_https) ||
         gets_names(rules.fallback_proxies);
}

// Takes the answer of one lookup. Its pipe owns it, so it goes away with the
// answer, or with the network service.
class Lookup : public network::ResolveHostClientBase {
 public:
  Lookup(const std::string& hostname,
         const std::vector<ResolveFlag>& flags,
         FirefoxDnsCallback callback)
      : hostname_(hostname), flags_(flags), callback_(std::move(callback)) {}
  Lookup(const Lookup&) = delete;
  Lookup& operator=(const Lookup&) = delete;
  ~Lookup() override {
    if (callback_) {
      std::move(callback_).Run(base::unexpected(kUnknownHost));
    }
  }

  void OnComplete(
      int result,
      const net::ResolveErrorInfo& resolve_error_info,
      const net::AddressList& resolved_addresses,
      const net::HostResolverEndpointResults& alternative_endpoints) override {
    if (result != net::OK) {
      std::move(callback_).Run(base::unexpected(
          Has(ResolveFlag::kOffline) ? "NS_ERROR_OFFLINE" : kUnknownHost));
      return;
    }
    api::dns::DNSRecord record;
    for (const net::IPEndPoint& endpoint : resolved_addresses) {
      std::string address = endpoint.ToStringWithoutPort();
      if (!std::ranges::contains(record.addresses, address)) {
        record.addresses.push_back(std::move(address));
      }
    }
    record.is_trr = resolve_error_info.from_secure_dns;
    if (Has(ResolveFlag::kCanonicalName)) {
      const std::vector<std::string>& names = resolved_addresses.dns_aliases();
      net::IPAddress literal;
      if (!names.empty()) {
        std::string_view name = names.front();
        if (name.ends_with('.')) {
          name.remove_suffix(1);
        }
        record.canonical_name = base::ToLowerASCII(name);
      } else if (literal.AssignFromIPLiteral(hostname_)) {
        record.canonical_name = hostname_;
      }
      // Else the name isn't known, as for some cached addresses. The hostname
      // in its place would tell the add-on that it is no alias.
    }
    std::move(callback_).Run(std::move(record));
  }

 private:
  bool Has(ResolveFlag flag) const {
    return std::ranges::contains(flags_, flag);
  }

  const std::string hostname_;
  const std::vector<ResolveFlag> flags_;
  FirefoxDnsCallback callback_;
};

// Chromium's parameters for Firefox's flags. A speculative lookup differs from
// others only while Firefox's prefetching is off, and Chromium always refuses
// the address of a name collision.
network::mojom::ResolveHostParametersPtr Parameters(
    const std::vector<ResolveFlag>& flags) {
  auto parameters = ResolveHostParameters::New();
  parameters->initial_priority = net::HIGHEST;
  for (ResolveFlag flag : flags) {
    switch (flag) {
      case ResolveFlag::kBypassCache:
        parameters->cache_usage = ResolveHostParameters::CacheUsage::DISALLOWED;
        break;
      case ResolveFlag::kCanonicalName:
        parameters->include_canonical_name_for_uncloaking = true;
        break;
      case ResolveFlag::kDisableIpv4:
        // Firefox looks up IPv4 addresses when both are disabled.
        if (parameters->dns_query_type == net::DnsQueryType::UNSPECIFIED) {
          parameters->dns_query_type = net::DnsQueryType::AAAA;
        }
        break;
      case ResolveFlag::kDisableIpv6:
        parameters->dns_query_type = net::DnsQueryType::A;
        break;
      case ResolveFlag::kDisableTrr:
        parameters->secure_dns_policy =
            network::mojom::SecureDnsPolicy::DISABLE;
        break;
      case ResolveFlag::kOffline:
        parameters->source = net::HostResolverSource::LOCAL_ONLY;
        break;
      case ResolveFlag::kPriorityLow:
        parameters->initial_priority = net::LOWEST;
        break;
      case ResolveFlag::kPriorityMedium:
        parameters->initial_priority = net::MEDIUM;
        break;
      case ResolveFlag::kAllowNameCollisions:
      case ResolveFlag::kSpeculate:
      case ResolveFlag::kNone:
        break;
    }
  }
  return parameters;
}

}  // namespace

void ResolveForFirefoxAddOn(const Extension& add_on,
                            content::BrowserContext& context,
                            const std::string& hostname,
                            const std::vector<ResolveFlag>& flags,
                            FirefoxDnsCallback callback) {
  net::IPAddress address;
  if (!address.AssignFromIPLiteral(hostname) && ProxyResolvesNames(context)) {
    std::move(callback).Run(base::unexpected("NS_ERROR_UNKNOWN_PROXY_HOST"));
    return;
  }

  mojo::PendingRemote<network::mojom::ResolveHostClient> client;
  mojo::MakeSelfOwnedReceiver(
      std::make_unique<Lookup>(hostname, flags, std::move(callback)),
      client.InitWithNewPipeAndPassReceiver());
  // No port and no scheme: the addresses of the name itself, as the bundled
  // uBlock Origin's lookup.
  context.GetDefaultStoragePartition()->GetNetworkContext()->ResolveHost(
      network::mojom::HostResolverHost::NewHostPortPair(
          net::HostPortPair(hostname, 0)),
      net::NetworkAnonymizationKey::CreateSameSite(
          net::SchemefulSite(add_on.origin())),
      Parameters(flags), std::move(client));
}

}  // namespace extensions
