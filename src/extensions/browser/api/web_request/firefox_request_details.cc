// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/api/web_request/firefox_request_details.h"

#include <map>
#include <optional>
#include <utility>

#include "base/no_destructor.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/containers_partition.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/navigation_handle_user_data.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_process_host.h"
#include "content/public/browser/security_principal.h"
#include "content/public/browser/site_instance.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/storage_partition_config.h"
#include "content/public/browser/web_contents.h"
#include "extensions/browser/api/declarative_net_request/firefox_resource_types.h"
#include "extensions/browser/api/declarative_net_request/utils.h"
#include "extensions/browser/api/web_request/permission_helper.h"
#include "extensions/browser/api/web_request/web_request_info.h"
#include "extensions/browser/api/web_request/web_request_permissions.h"
#include "extensions/browser/extension_api_frame_id_map.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/common/api/declarative_net_request.h"
#include "extensions/common/api/web_request/web_request_resource_type.h"
#include "extensions/common/extension.h"
#include "extensions/common/extension_set.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/firefox_cookie_store.h"
#include "extensions/common/mojom/api_permission_id.mojom-shared.h"
#include "extensions/common/permissions/permissions_data.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/mojom/fetch_api.mojom-shared.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace extensions {

namespace dnr_api = api::declarative_net_request;

namespace {

constexpr char kOriginUrl[] = "originUrl";
constexpr char kDocumentUrl[] = "documentUrl";
constexpr char kFrameAncestors[] = "frameAncestors";

// The address of the page in `frame`, or of the site it belongs to when it has
// none (about:blank). Empty for one without an origin, such as a sandboxed
// frame, as in Firefox.
GURL PageUrl(content::RenderFrameHost& frame) {
  const url::Origin& origin = frame.GetLastCommittedOrigin();
  if (origin.opaque()) {
    return GURL();
  }
  const GURL& url = frame.GetLastCommittedURL();
  return origin.IsSameOriginWith(url) ? url.GetWithoutRef() : origin.GetURL();
}

// The address of the page that started a navigation, for as long as the
// navigation lasts.
class NavigationOrigin
    : public content::NavigationHandleUserData<NavigationOrigin> {
 public:
  ~NavigationOrigin() override { Urls().erase(navigation_id_); }

  // By the navigations' IDs.
  static std::map<int64_t, GURL>& Urls() {
    static base::NoDestructor<std::map<int64_t, GURL>> urls;
    return *urls;
  }

 private:
  friend content::NavigationHandleUserData<NavigationOrigin>;

  NavigationOrigin(content::NavigationHandle& navigation, const GURL& url)
      : navigation_id_(navigation.GetNavigationId()) {
    Urls()[navigation_id_] = url;
  }

  const int64_t navigation_id_;

  NAVIGATION_HANDLE_USER_DATA_KEY_DECL();
};

NAVIGATION_HANDLE_USER_DATA_KEY_IMPL(NavigationOrigin);

// The navigation ends at commit or cancellation. On cancellation the
// renderer closes the factory pipe, and a destroyed factory's weak
// callback does nothing.
class PendingDocument
    : public content::NavigationHandleUserData<PendingDocument> {
 public:
  explicit PendingDocument(content::NavigationHandle&) {}
  ~PendingDocument() override { bindings.Notify(); }

  base::OnceClosureList bindings;

 private:
  friend content::NavigationHandleUserData<PendingDocument>;
  NAVIGATION_HANDLE_USER_DATA_KEY_DECL();
};

NAVIGATION_HANDLE_USER_DATA_KEY_IMPL(PendingDocument);

void SetUrl(base::DictValue& details, const char* key, const GURL& url) {
  if (url.is_valid()) {
    details.Set(key, url.spec());
  }
}

// The document that `info`'s request belongs to, which for a frame's own page
// is the one with the frame in it. Null once another document took its place in
// the frame: the first event that an add-on gets may be the request's last.
content::RenderFrameHost* DocumentOf(const WebRequestInfo& info) {
  content::RenderFrameHost* frame = content::RenderFrameHost::FromID(
      info.is_navigation_request ? info.parent_routing_id : info.global_id);
  const ExtensionApiFrameIdMap::DocumentId& id =
      info.is_navigation_request ? info.frame_data.parent_document_id
                                 : info.frame_data.document_id;
  if (frame && id && ExtensionApiFrameIdMap::GetDocumentId(frame) != id) {
    return nullptr;
  }
  return frame;
}

base::DictValue MakeDetails(const WebRequestInfo& info,
                            content::BrowserContext* context) {
  auto details =
      base::DictValue()
          .Set("cookieStoreId", FirefoxCookieStoreOf(info, context))
          .Set("incognito", context->IsOffTheRecord())
          .Set("thirdParty", IsFirefoxThirdParty(info))
          .Set("urlClassification", FirefoxUrlClassification());
  if (info.firefox_type) {
    details.Set("type", dnr_api::ToString(*info.firefox_type));
  }

  content::RenderFrameHost* document = DocumentOf(info);
  // A worker is its own document in Firefox.
  const bool from_worker =
      !info.is_navigation_request && info.firefox_origin_url.is_valid();
  if (from_worker) {
    SetUrl(details, kDocumentUrl, info.firefox_origin_url);
  } else if (document) {
    SetUrl(details, kDocumentUrl, PageUrl(*document));
  }

  if (info.firefox_origin_url.is_valid()) {
    SetUrl(details, kOriginUrl, info.firefox_origin_url);
  } else if (!info.is_navigation_request && document) {
    SetUrl(details, kOriginUrl, PageUrl(*document));
  } else if (info.initiator) {
    // A worker whose script isn't known, or a page that went away.
    SetUrl(details, kOriginUrl, info.initiator->GetURL());
  }

  if (document || info.is_navigation_request) {
    base::ListValue ancestors;
    content::RenderFrameHost* ancestor =
        info.is_navigation_request ? document
                                   : document->GetParentOrOuterDocument();
    for (; ancestor; ancestor = ancestor->GetParentOrOuterDocument()) {
      ancestors.Append(
          base::DictValue()
              .Set("url", PageUrl(*ancestor).possibly_invalid_spec())
              .Set("frameId", ExtensionApiFrameIdMap::GetFrameId(ancestor)));
    }
    details.Set(kFrameAncestors, std::move(ancestors));
  }
  return details;
}

}  // namespace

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

base::OnceClosureList* FirefoxPendingDocument(
    content::ContentBrowserClient::URLLoaderFactoryType type,
    int process_id,
    int routing_id) {
  if (type != content::ContentBrowserClient::URLLoaderFactoryType::
                  kDocumentSubResource) {
    return nullptr;
  }
  auto* frame = content::RenderFrameHost::FromID(process_id, routing_id);
  if (!frame) {
    return nullptr;
  }
  content::NavigationHandle* newest = nullptr;
  for (auto handle : frame->GetPendingCommitCrossDocumentNavigations()) {
    if (handle->IsWaitingToCommit() &&
        (!newest || newest->NavigationStart() < handle->NavigationStart())) {
      newest = &*handle;
    }
  }
  if (!newest) {
    return nullptr;
  }
  for (const auto& extension :
       ExtensionRegistry::Get(frame->GetBrowserContext())->enabled_extensions()) {
    const auto* permissions = extension->permissions_data();
    if (IsFirefoxAddOn(*extension) &&
        (permissions->HasAPIPermission(mojom::APIPermissionID::kWebRequest) ||
         permissions->HasAPIPermission(mojom::APIPermissionID::kProxy))) {
      return &PendingDocument::GetOrCreateForNavigationHandle(*newest)->bindings;
    }
  }
  return nullptr;
}

std::string FirefoxCookieStoreOf(const WebRequestInfo& info,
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

base::DictValue FirefoxUrlClassification() {
  return base::DictValue()
      .Set("firstParty", base::ListValue())
      .Set("thirdParty", base::ListValue());
}

bool IsFirefoxThirdParty(const WebRequestInfo& info) {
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

void KeepFirefoxOriginUrl(content::NavigationHandle& navigation) {
  if (!navigation.GetInitiatorFrameToken()) {
    return;
  }
  content::RenderFrameHost* frame = content::RenderFrameHost::FromFrameToken(
      content::GlobalRenderFrameHostToken(
          navigation.GetInitiatorProcessId(),
          *navigation.GetInitiatorFrameToken()));
  if (frame) {
    NavigationOrigin::CreateForNavigationHandle(navigation, PageUrl(*frame));
  }
}

GURL FirefoxOriginUrl(
    const network::ResourceRequest& request,
    std::optional<int64_t> navigation_id,
    content::ContentBrowserClient::URLLoaderFactoryType type) {
  if (navigation_id) {
    const auto& urls = NavigationOrigin::Urls();
    auto url = urls.find(*navigation_id);
    return url == urls.end() ? GURL() : url->second;
  }
  using Type = content::ContentBrowserClient::URLLoaderFactoryType;
  if ((type != Type::kWorkerSubResource &&
       type != Type::kServiceWorkerSubResource) ||
      !request.request_initiator ||
      !request.request_initiator->IsSameOriginWith(request.referrer) ||
      // All that another site gets by default, and no more than the initiator.
      request.referrer == request.request_initiator->GetURL()) {
    return GURL();
  }
  return request.referrer;
}

std::optional<dnr_api::ResourceType> FirefoxRequestType(
    const network::ResourceRequest& request,
    WebRequestResourceType type) {
  using Destination = network::mojom::RequestDestination;
  switch (type) {
    case WebRequestResourceType::SCRIPT:
      if (request.destination == Destination::kJson) {
        return dnr_api::ResourceType::kJson;
      }
      if (request.destination == Destination::kText) {
        return dnr_api::ResourceType::kOther;
      }
      return std::nullopt;
    case WebRequestResourceType::STYLESHEET:
      if (request.destination == Destination::kXslt) {
        return dnr_api::ResourceType::kXslt;
      }
      return std::nullopt;
    case WebRequestResourceType::PING:
      // Only the ping of a link has this header, and a page can't add it to a
      // beacon.
      if (request.headers.HasHeader("Ping-To")) {
        return std::nullopt;
      }
      return dnr_api::ResourceType::kBeacon;
    case WebRequestResourceType::OTHER:
      if (request.destination == Destination::kManifest) {
        return dnr_api::ResourceType::kWebManifest;
      }
      if (request.destination == Destination::kAudioWorklet ||
          request.destination == Destination::kPaintWorklet) {
        return dnr_api::ResourceType::kScript;
      }
      return std::nullopt;
    case WebRequestResourceType::WEBBUNDLE:
      return dnr_api::ResourceType::kOther;
    default:
      return std::nullopt;
  }
}

WebRequestResourceType FirefoxFilterType(const WebRequestInfo& info) {
  if (!info.firefox_type) {
    return info.web_request_type;
  }
  return declarative_net_request::FirefoxTypeBit(*info.firefox_type)
             ? WebRequestResourceType::WEBBUNDLE
             : declarative_net_request::GetWebRequestResourceType(
                   *info.firefox_type);
}

bool IsFirefoxListenerExtension(content::BrowserContext* context,
                                const ExtensionId& extension_id) {
  const Extension* extension =
      ExtensionRegistry::Get(context)->GetInstalledExtension(extension_id);
  return extension && IsFirefoxAddOn(*extension);
}

void UpdateFirefoxRequestDetails(const WebRequestInfo& info,
                                 content::BrowserContext* context) {
  if (!info.firefox_details) {
    info.firefox_details = MakeDetails(info, context);
  }
  info.firefox_details->Set("requestSize",
                            static_cast<double>(info.firefox_request_size));
  info.firefox_details->Set("responseSize",
                            static_cast<double>(info.firefox_response_size));
}

void AddFirefoxRequestDetails(const WebRequestInfo& info,
                              PermissionHelper* permission_helper,
                              const ExtensionId& extension_id,
                              bool crosses_incognito,
                              base::DictValue& details) {
  const Extension* extension =
      permission_helper->extension_registry()->enabled_extensions().GetByID(
          extension_id);
  if (!extension || !IsFirefoxAddOn(*extension)) {
    return;
  }
  const int tab_id = details.FindInt("tabId").value_or(-1);
  // An add-on for every host gets a file: page's address without access to
  // files too, as in Firefox.
  const bool has_all_hosts = extension->permissions_data()
                                 ->active_permissions()
                                 .HasEffectiveAccessToAllHosts();
  auto has_access = [&](const std::string& url) {
    const GURL page(url);
    return (has_all_hosts && page.SchemeIsFile()) ||
           WebRequestPermissions::CanExtensionAccessInitiator(
               permission_helper, extension_id, url::Origin::Create(page),
               tab_id, crosses_incognito);
  };

  base::DictValue shown = info.firefox_details->Clone();
  for (const char* key : {kOriginUrl, kDocumentUrl}) {
    const std::string* url = shown.FindString(key);
    if (url && !has_access(*url)) {
      shown.Remove(key);
    }
  }
  if (base::ListValue* ancestors = shown.FindList(kFrameAncestors)) {
    for (base::Value& ancestor : *ancestors) {
      const std::string* url = ancestor.GetDict().FindString("url");
      if (!url->empty() && !has_access(*url)) {
        ancestor.GetDict().Set("url", "");
      }
    }
  }
  details.Merge(std::move(shown));
}

}  // namespace extensions
