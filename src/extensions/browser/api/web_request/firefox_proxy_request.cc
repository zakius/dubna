// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/api/web_request/firefox_proxy_request.h"

#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/containers/adapters.h"
#include "base/functional/bind.h"
#include "base/memory/raw_ptr.h"
#include "base/no_destructor.h"
#include "base/time/time.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/containers_partition.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_process_host.h"
#include "content/public/browser/security_principal.h"
#include "content/public/browser/site_instance.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/storage_partition_config.h"
#include "content/public/browser/web_contents.h"
#include "extensions/browser/api/web_request/web_request_event_details.h"
#include "extensions/browser/api/web_request/web_request_info.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/common/api/web_request/web_request_resource_type.h"
#include "extensions/common/extension.h"
#include "extensions/common/extension_set.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/firefox_cookie_store.h"
#include "extensions/common/mojom/api_permission_id.mojom-shared.h"
#include "extensions/common/permissions/permissions_data.h"
#include "net/base/firefox_proxy_request.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace extensions {

namespace {

// The requests by their key, of every profile: the network service's IDs are
// unique among all requests of a process.
std::map<uint64_t, const WebRequestInfo*>& Requests() {
  static base::NoDestructor<std::map<uint64_t, const WebRequestInfo*>> requests;
  return *requests;
}

struct WebSocket {
  raw_ptr<const WebRequestInfo> info;
  // Only to tell profiles apart.
  raw_ptr<const content::BrowserContext> context;
};

// The WebSockets, in the order they were opened.
std::vector<WebSocket>& WebSockets() {
  static base::NoDestructor<std::vector<WebSocket>> web_sockets;
  return *web_sockets;
}

std::map<content::BrowserContext*, FirefoxProxySource*>& Sources() {
  static base::NoDestructor<
      std::map<content::BrowserContext*, FirefoxProxySource*>>
      sources;
  return *sources;
}

// The cookieStoreId of the storage partition that `info`'s request is made in,
// as far as the browser can tell before the network service has it.
std::string CookieStoreOf(const WebRequestInfo& info,
                          content::BrowserContext* context) {
  if (context->IsOffTheRecord()) {
    return kFirefoxPrivateCookieStore;
  }
  std::optional<content::StoragePartitionConfig> config;
  if (content::WebContents* contents =
          content::WebContents::FromFrameTreeNodeId(
              info.navigation_frame_tree_node_id)) {
    config = contents->GetSiteInstance()
                 ->GetSecurityPrincipal()
                 .GetStoragePartitionConfig();
  } else if (content::RenderProcessHost* process =
                 content::RenderProcessHost::FromID(info.global_id.child_id)) {
    config = process->GetStoragePartition()->GetConfig();
  }
  if (config && content::IsContainersPartition(*config)) {
    return FirefoxContainerStoreId(config->partition_name());
  }
  return kFirefoxDefaultCookieStore;
}

// Whether a Firefox add-on may see webRequest's events.
bool HasFirefoxWebRequest(content::BrowserContext* context) {
  for (const auto& extension :
       ExtensionRegistry::Get(context)->enabled_extensions()) {
    if (IsFirefoxAddOn(*extension) &&
        extension->permissions_data()->HasAPIPermission(
            mojom::APIPermissionID::kWebRequest)) {
      return true;
    }
  }
  return false;
}

// Whether a request to `info`'s URL resolves its proxy for `url`, which is
// only the origin for https: and wss:.
bool IsFor(const WebRequestInfo& info, const GURL& url) {
  return info.url.scheme() == url.scheme() && info.url.host() == url.host() &&
         info.url.EffectiveIntPort() == url.EffectiveIntPort();
}

const WebRequestInfo* Find(const content::BrowserContext* context,
                           uint64_t key,
                           const GURL& url) {
  if (key != net::kNoFirefoxProxyRequest) {
    auto it = Requests().find(key);
    if (it != Requests().end() && IsFor(*it->second, url)) {
      return it->second;
    }
    return nullptr;
  }
  if (!url.SchemeIsWSOrWSS()) {
    return nullptr;
  }
  for (const WebSocket& web_socket : base::Reversed(WebSockets())) {
    // One with a response has its connection.
    if (web_socket.context == context && !web_socket.info->response_headers &&
        IsFor(*web_socket.info, url)) {
      return web_socket.info;
    }
  }
  return nullptr;
}

// Firefox's name for a request's type. It has none for Chromium's
// webtransport and webbundle.
std::string TypeName(WebRequestResourceType type) {
  if (type == WebRequestResourceType::WEB_TRANSPORT ||
      type == WebRequestResourceType::WEBBUNDLE) {
    return "other";
  }
  return WebRequestResourceTypeToString(type);
}

// Whether the request goes to another site than the page its frame is in, or,
// outside a frame, than the worker that made it.
bool IsThirdParty(const WebRequestInfo& info) {
  if (info.web_request_type == WebRequestResourceType::MAIN_FRAME) {
    return false;
  }
  std::optional<url::Origin> page = info.initiator;
  if (content::RenderFrameHost* frame =
          content::RenderFrameHost::FromID(info.parent_routing_id)) {
    page = frame->GetOutermostMainFrame()->GetLastCommittedOrigin();
  }
  return page &&
         !net::registry_controlled_domains::SameDomainOrHost(
             info.url, *page,
             net::registry_controlled_domains::INCLUDE_PRIVATE_REGISTRIES);
}

}  // namespace

void SetFirefoxProxySource(content::BrowserContext* context,
                           FirefoxProxySource* source) {
  if (source) {
    Sources()[context] = source;
  } else {
    Sources().erase(context);
  }
}

FirefoxProxyRequestEntry::FirefoxProxyRequestEntry() = default;

FirefoxProxyRequestEntry::~FirefoxProxyRequestEntry() {
  if (!info_) {
    return;
  }
  if (key_ == net::kNoFirefoxProxyRequest) {
    std::erase_if(WebSockets(), [this](const WebSocket& web_socket) {
      return web_socket.info == info_;
    });
    return;
  }
  // A later request may have taken the browser's own ID over.
  auto it = Requests().find(key_);
  if (it != Requests().end() && it->second == info_) {
    Requests().erase(it);
  }
}

void FirefoxProxyRequestEntry::Add(WebRequestInfo& info,
                                   int render_process_id,
                                   int32_t request_id) {
  key_ = net::FirefoxProxyRequestKey(render_process_id, request_id);
  if (key_ == net::kNoFirefoxProxyRequest) {
    return;
  }
  info_ = &info;
  Requests()[key_] = &info;
}

void FirefoxProxyRequestEntry::AddWebSocket(WebRequestInfo& info,
                                            content::BrowserContext* context) {
  info_ = &info;
  WebSockets().push_back({&info, context});
}

bool FirefoxProxyRequestEntry::FindProxies(content::BrowserContext* context,
                                           base::OnceClosure resume) {
  // Webview guests' and privileged pages' requests are hidden from webRequest.
  if (!info_ || !cookie_store_id_.empty() || info_->is_web_view ||
      info_->is_privileged ||
      !(info_->url.SchemeIsHTTPOrHTTPS() || info_->url.SchemeIsWSOrWSS()) ||
      !HasFirefoxWebRequest(context)) {
    return false;
  }
  auto source = Sources().find(context);
  if (source == Sources().end()) {
    return false;
  }
  cookie_store_id_ = CookieStoreOf(*info_, context);
  source->second->FindProxies(
      info_->url, key_, cookie_store_id_,
      base::BindOnce(&FirefoxProxyRequestEntry::OnProxies,
                     weak_factory_.GetWeakPtr(), base::Unretained(context)));
  if (answered_) {
    return false;
  }
  resume_ = std::move(resume);
  return true;
}

void FirefoxProxyRequestEntry::OnProxies(content::BrowserContext* context,
                                         const net::ProxyList& proxies) {
  answered_ = true;
  proxies_ = proxies;
  if (!proxies_.IsEmpty()) {
    info_->firefox_proxy = proxies_.First();
  }
  // When the profile shuts down, the asks still open are answered, but the
  // request must not go on to services that shut down too.
  if (resume_ && !context->ShutdownStarted()) {
    std::move(resume_).Run();
  }
}

const net::ProxyList* FirefoxProxyRequestEntry::proxies(
    const std::string& cookie_store_id) const {
  return !proxies_.IsEmpty() && cookie_store_id == cookie_store_id_ ? &proxies_
                                                                    : nullptr;
}

net::ProxyChain FirefoxProxyRequestEntry::WithOptions(
    const net::ProxyChain& proxy) const {
  if (!proxy.IsValid()) {
    return proxy;
  }
  for (const net::ProxyChain& found : proxies_.AllChains()) {
    if (found.proxy_servers() == proxy.proxy_servers()) {
      return found;
    }
  }
  return net::ProxyChain(proxy.proxy_servers());
}

FirefoxProxyRequest GetFirefoxProxyRequest(content::BrowserContext* context,
                                           uint64_t key,
                                           const GURL& url) {
  FirefoxProxyRequest request;
  const WebRequestInfo* info = Find(context, key, url);
  // Webview guests' and privileged pages' requests are hidden from webRequest:
  // an add-on learns only that there is a request, as of the browser's own.
  if (!info || info->is_web_view || info->is_privileged) {
    request.details =
        base::DictValue()
            .Set("url", url.spec())
            .Set("method", "GET")
            .Set("type", key == net::kSpeculativeFirefoxProxyRequest
                             ? "speculative"
                             : "other")
            .Set("tabId", extension_misc::kUnknownTabId)
            .Set("frameId", -1)
            .Set("parentFrameId", -1)
            .Set("timeStamp", base::Time::Now().InMillisecondsFSinceUnixEpoch())
            .Set("thirdParty", false)
            .Set("fromCache", false);
    return request;
  }
  request.details =
      WebRequestEventDetails(*info, /*extra_info_spec=*/0).GetAndClearDict();
  // Chromium's own.
  request.details.Remove("frameType");
  request.details.Remove("documentLifecycle");
  request.details.Set("type", TypeName(info->web_request_type));
  request.details.Set("thirdParty", IsThirdParty(*info));
  request.details.Set("fromCache", false);
  request.window_id = info->frame_data.window_id;
  return request;
}

const net::ProxyList* GetFirefoxProxies(content::BrowserContext* context,
                                        uint64_t key,
                                        const GURL& url,
                                        const std::string& cookie_store_id) {
  const WebRequestInfo* info = Find(context, key, url);
  return info ? info->firefox_proxy_request.proxies(cookie_store_id) : nullptr;
}

bool NeedsFirefoxProxyRequests(const Extension& extension) {
  return IsFirefoxAddOn(extension) &&
         extension.permissions_data()->HasAPIPermission(
             mojom::APIPermissionID::kProxy);
}

}  // namespace extensions
