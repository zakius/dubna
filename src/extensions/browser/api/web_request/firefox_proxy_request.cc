// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/api/web_request/firefox_proxy_request.h"

#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/containers/adapters.h"
#include "base/no_destructor.h"
#include "base/time/time.h"
#include "content/public/browser/render_frame_host.h"
#include "extensions/browser/api/web_request/web_request_event_details.h"
#include "extensions/browser/api/web_request/web_request_info.h"
#include "extensions/common/api/web_request/web_request_resource_type.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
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

// The WebSockets, in the order they were opened.
std::vector<const WebRequestInfo*>& WebSockets() {
  static base::NoDestructor<std::vector<const WebRequestInfo*>> web_sockets;
  return *web_sockets;
}

// Whether a request to `info`'s URL resolves its proxy for `url`, which is
// only the origin for https: and wss:.
bool IsFor(const WebRequestInfo& info, const GURL& url) {
  return info.url.scheme() == url.scheme() && info.url.host() == url.host() &&
         info.url.EffectiveIntPort() == url.EffectiveIntPort();
}

const WebRequestInfo* Find(uint64_t key, const GURL& url) {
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
  for (const WebRequestInfo* info : base::Reversed(WebSockets())) {
    // One with a response has its connection.
    if (!info->response_headers && IsFor(*info, url)) {
      return info;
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

FirefoxProxyRequestEntry::FirefoxProxyRequestEntry() = default;

FirefoxProxyRequestEntry::~FirefoxProxyRequestEntry() {
  if (!info_) {
    return;
  }
  if (key_ == net::kNoFirefoxProxyRequest) {
    std::erase(WebSockets(), info_.get());
    return;
  }
  // A later request may have taken the browser's own ID over.
  auto it = Requests().find(key_);
  if (it != Requests().end() && it->second == info_) {
    Requests().erase(it);
  }
}

void FirefoxProxyRequestEntry::Add(const WebRequestInfo& info,
                                   int render_process_id,
                                   int32_t request_id) {
  key_ = net::FirefoxProxyRequestKey(render_process_id, request_id);
  if (key_ == net::kNoFirefoxProxyRequest) {
    return;
  }
  info_ = &info;
  Requests()[key_] = &info;
}

void FirefoxProxyRequestEntry::AddWebSocket(const WebRequestInfo& info) {
  info_ = &info;
  WebSockets().push_back(&info);
}

FirefoxProxyRequest GetFirefoxProxyRequest(uint64_t key, const GURL& url) {
  FirefoxProxyRequest request;
  const WebRequestInfo* info = Find(key, url);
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

bool NeedsFirefoxProxyRequests(const Extension& extension) {
  return IsFirefoxAddOn(extension) &&
         extension.permissions_data()->HasAPIPermission(
             mojom::APIPermissionID::kProxy);
}

}  // namespace extensions
