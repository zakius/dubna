// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_API_WEB_REQUEST_FIREFOX_REQUEST_DETAILS_H_
#define EXTENSIONS_BROWSER_API_WEB_REQUEST_FIREFOX_REQUEST_DETAILS_H_

#include <string>

#include "base/values.h"
#include "extensions/common/extension_id.h"

class GURL;

namespace content {
class BrowserContext;
class NavigationHandle;
}  // namespace content

// Firefox add-ons (dubna's webextensions/README.md): what Firefox's webRequest
// events say about a request besides Chromium's details: cookieStoreId,
// incognito, thirdParty, urlClassification, originUrl, documentUrl and
// frameAncestors.
namespace extensions {

class PermissionHelper;
struct WebRequestInfo;

// Whether a Firefox add-on may see webRequest's events in `context`.
bool HasFirefoxWebRequest(content::BrowserContext* context);

// The cookieStoreId of the storage partition that `info`'s request is made in,
// as far as the browser can tell before the network service has it.
std::string FirefoxCookieStoreOf(const WebRequestInfo& info,
                                 content::BrowserContext* context);

// Whether the request goes to another site than the page its frame is in, or,
// outside a frame, than the worker that made it.
bool IsFirefoxThirdParty(const WebRequestInfo& info);

// The address of the page that starts `navigation`, empty if no page does.
GURL FirefoxOriginUrl(content::NavigationHandle& navigation);

// These details of `info`'s request in `context`, whose `origin_url` is
// FirefoxOriginUrl() for a navigation. Empty while no Firefox add-on may see
// the request.
base::DictValue GetFirefoxRequestDetails(const WebRequestInfo& info,
                                         content::BrowserContext* context,
                                         const GURL& origin_url);

// Adds `firefox_details`, which GetFirefoxRequestDetails() made, to an event's
// `details` if the extension is a Firefox add-on. Of a page that the add-on
// has no access to it doesn't get the address, as Chromium hides the
// initiator: Firefox gives it.
void AddFirefoxRequestDetails(const base::DictValue& firefox_details,
                              PermissionHelper* permission_helper,
                              const ExtensionId& extension_id,
                              bool crosses_incognito,
                              base::DictValue& details);

}  // namespace extensions

#endif  // EXTENSIONS_BROWSER_API_WEB_REQUEST_FIREFOX_REQUEST_DETAILS_H_
