// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_API_WEB_REQUEST_FIREFOX_REQUEST_DETAILS_H_
#define EXTENSIONS_BROWSER_API_WEB_REQUEST_FIREFOX_REQUEST_DETAILS_H_

#include <optional>
#include <string>

#include "base/callback_list.h"
#include "base/values.h"
#include "content/public/browser/content_browser_client.h"
#include "extensions/common/api/declarative_net_request.h"
#include "extensions/common/api/web_request/web_request_resource_type.h"
#include "extensions/common/extension_id.h"

class GURL;

namespace content {
class BrowserContext;
class NavigationHandle;
}  // namespace content

namespace network {
struct ResourceRequest;
}  // namespace network

// Firefox add-ons (dubna's webextensions/README.md): what Firefox's webRequest
// events say about a request besides Chromium's details: cookieStoreId,
// incognito, thirdParty, urlClassification, originUrl, documentUrl,
// frameAncestors, requestSize, responseSize and Firefox's types, such as
// "json".
//
// Every request of every page passes here, so only an event that a Firefox
// add-on's listener matches has them made (WebRequestEventRouter's
// DispatchEvent()). WebRequestInfo keeps them for the request's later events.
namespace extensions {

class PermissionHelper;
struct WebRequestInfo;

// Whether a Firefox add-on may see webRequest's events in `context`.
bool HasFirefoxWebRequest(content::BrowserContext* context);

// A document's first subresources can reach webRequest before the renderer's
// commit acknowledgement. Queue the factory binding on the navigation in
// that case, so webRequest and proxy.onRequest see the new document's ID.
base::OnceClosureList* FirefoxPendingDocument(
    content::ContentBrowserClient::URLLoaderFactoryType type,
    int process_id,
    int routing_id);

// The cookieStoreId of the storage partition that `info`'s request is made in,
// as far as the browser can tell before the network service has it.
std::string FirefoxCookieStoreOf(const WebRequestInfo& info,
                                 content::BrowserContext* context);

// Firefox supplies both arrays even without tracker lists. Speculative
// connections have no channel and get no classification.
base::DictValue FirefoxUrlClassification();

// Whether the request goes to another site than the page its frame is in, or,
// outside a frame, than the worker that made it.
bool IsFirefoxThirdParty(const WebRequestInfo& info);

// Keeps the address of the page that starts `navigation`, if one does, while
// the navigation lasts: webRequest sees only the navigation's ID.
void KeepFirefoxOriginUrl(content::NavigationHandle& navigation);

// WebRequestInfo's `firefox_origin_url`, which the request's frame can't tell:
// the page that started the navigation `navigation_id`, or the script of the
// worker that makes `request`. The browser knows a worker's script only by the
// referrer, so this is empty where the referrer policy cuts it, which by
// default is to another site. Empty for a page's other requests.
GURL FirefoxOriginUrl(const network::ResourceRequest& request,
                      std::optional<int64_t> navigation_id,
                      content::ContentBrowserClient::URLLoaderFactoryType type);

// WebRequestInfo's `firefox_type`: the type of `request` for Firefox add-ons
// where it isn't Chromium's `type`. Their declarativeNetRequest rules match it
// too, and its enum has the types of both browsers.
std::optional<api::declarative_net_request::ResourceType> FirefoxRequestType(
    const network::ResourceRequest& request,
    WebRequestResourceType type);

// The type to look for in the filter of a Firefox add-on's listener. WEBBUNDLE
// stands for each type that only Firefox has: firefox_web_request.js puts it in
// the filter and then tells them apart.
WebRequestResourceType FirefoxFilterType(const WebRequestInfo& info);

// Whether the listeners of `extension_id` are a Firefox add-on's.
bool IsFirefoxListenerExtension(content::BrowserContext* context,
                                const ExtensionId& extension_id);

// Brings `info.firefox_details`, those of its request in `context`, up to date.
void UpdateFirefoxRequestDetails(const WebRequestInfo& info,
                                 content::BrowserContext* context);

// Adds `info.firefox_details` to an event's `details` if the extension is a
// Firefox add-on. Of a page that the add-on has no access to it doesn't get
// the address, as Chromium hides the initiator: Firefox gives it.
void AddFirefoxRequestDetails(const WebRequestInfo& info,
                              PermissionHelper* permission_helper,
                              const ExtensionId& extension_id,
                              bool crosses_incognito,
                              base::DictValue& details);

}  // namespace extensions

#endif  // EXTENSIONS_BROWSER_API_WEB_REQUEST_FIREFOX_REQUEST_DETAILS_H_
