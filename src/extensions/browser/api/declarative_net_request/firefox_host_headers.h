// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_API_DECLARATIVE_NET_REQUEST_FIREFOX_HOST_HEADERS_H_
#define EXTENSIONS_BROWSER_API_DECLARATIVE_NET_REQUEST_FIREFOX_HOST_HEADERS_H_

#include <string_view>
#include <vector>

#include "extensions/common/extension_id.h"

namespace content {
class BrowserContext;
}  // namespace content

namespace extensions::declarative_net_request {

struct RequestAction;

// Firefox add-ons (dubna's webextensions/README.md): takes each Host header out
// of their `actions` that names a host the add-on has no permission for. The
// request then keeps its own, or gets the one of the next rule. Actions of
// other extensions stay as they are.
void RemoveRefusedHostHeaders(content::BrowserContext* browser_context,
                              std::vector<RequestAction>& actions);

// The same check for a header that a blocking webRequest listener of
// `extension_id` sets: whether it is a Host header that a Firefox add-on has
// no permission for.
bool IsRefusedHostHeader(content::BrowserContext* browser_context,
                         const ExtensionId& extension_id,
                         std::string_view name,
                         std::string_view value);

}  // namespace extensions::declarative_net_request

#endif  // EXTENSIONS_BROWSER_API_DECLARATIVE_NET_REQUEST_FIREFOX_HOST_HEADERS_H_
