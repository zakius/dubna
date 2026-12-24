// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/api/web_request/firefox_request_details.h"

#include <optional>
#include <utility>

#include "content/public/browser/browser_context.h"
#include "content/public/browser/containers_partition.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_process_host.h"
#include "content/public/browser/security_principal.h"
#include "content/public/browser/site_instance.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/storage_partition_config.h"
#include "content/public/browser/web_contents.h"
#include "extensions/browser/api/web_request/permission_helper.h"
#include "extensions/browser/api/web_request/web_request_info.h"
#include "extensions/browser/api/web_request/web_request_permissions.h"
#include "extensions/browser/extension_api_frame_id_map.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/common/api/web_request/web_request_resource_type.h"
#include "extensions/common/extension.h"
#include "extensions/common/extension_set.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/firefox_cookie_store.h"
#include "extensions/common/mojom/api_permission_id.mojom-shared.h"
#include "extensions/common/permissions/permissions_data.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace extensions {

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

void SetUrl(base::DictValue& details, const char* key, const GURL& url) {
  if (url.is_valid()) {
    details.Set(key, url.spec());
  }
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

GURL FirefoxOriginUrl(content::NavigationHandle& navigation) {
  if (!navigation.GetInitiatorFrameToken()) {
    return GURL();
  }
  content::RenderFrameHost* frame = content::RenderFrameHost::FromFrameToken(
      content::GlobalRenderFrameHostToken(
          navigation.GetInitiatorProcessId(),
          *navigation.GetInitiatorFrameToken()));
  return frame ? PageUrl(*frame) : GURL();
}

base::DictValue GetFirefoxRequestDetails(const WebRequestInfo& info,
                                         content::BrowserContext* context,
                                         const GURL& origin_url) {
  if (!HasFirefoxWebRequest(context)) {
    return base::DictValue();
  }
  auto details =
      base::DictValue()
          .Set("cookieStoreId", FirefoxCookieStoreOf(info, context))
          .Set("incognito", context->IsOffTheRecord())
          .Set("thirdParty", IsFirefoxThirdParty(info))
          // Firefox's lists of trackers, which this browser doesn't have.
          .Set("urlClassification", base::DictValue()
                                        .Set("firstParty", base::ListValue())
                                        .Set("thirdParty", base::ListValue()));

  // The document that the request belongs to, which for a frame's own page is
  // the one with the frame in it.
  content::RenderFrameHost* document = content::RenderFrameHost::FromID(
      info.is_navigation_request ? info.parent_routing_id : info.global_id);
  if (document) {
    SetUrl(details, kDocumentUrl, PageUrl(*document));
  }

  if (info.is_navigation_request && origin_url.is_valid()) {
    SetUrl(details, kOriginUrl, origin_url);
  } else if (!info.is_navigation_request && document) {
    SetUrl(details, kOriginUrl, PageUrl(*document));
  } else if (info.initiator) {
    // A worker, or a page that went away.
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

void AddFirefoxRequestDetails(const base::DictValue& firefox_details,
                              PermissionHelper* permission_helper,
                              const ExtensionId& extension_id,
                              bool crosses_incognito,
                              base::DictValue& details) {
  if (firefox_details.empty()) {
    return;
  }
  const Extension* extension =
      permission_helper->extension_registry()->enabled_extensions().GetByID(
          extension_id);
  if (!extension || !IsFirefoxAddOn(*extension)) {
    return;
  }
  const int tab_id = details.FindInt("tabId").value_or(-1);
  auto has_access = [&](const std::string& url) {
    return WebRequestPermissions::CanExtensionAccessInitiator(
        permission_helper, extension_id, url::Origin::Create(GURL(url)), tab_id,
        crosses_incognito);
  };

  base::DictValue shown = firefox_details.Clone();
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
