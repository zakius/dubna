// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_API_WEB_REQUEST_FIREFOX_FROM_CACHE_H_
#define EXTENSIONS_BROWSER_API_WEB_REQUEST_FIREFOX_FROM_CACHE_H_

#include "base/values.h"
#include "extensions/common/extension_id.h"

// Firefox add-ons (dubna's webextensions/README.md): fromCache in the details
// of webRequest.onHeadersReceived, where Chromium has it only in the events
// after.
//
// While any extension listens with extraHeaders, as uBlock Origin does, the
// network service asks the browser about the headers before it sends the
// response. What it asks with is no response head but the headers, the address
// and net::SSLInfo, so SSLInfo says there whether they are the cache's.
namespace extensions {

class PermissionHelper;

// Sets fromCache in `details`, those of an onHeadersReceived for
// `extension_id`, if that is a Firefox add-on.
void AddFirefoxFromCache(bool from_cache,
                         const PermissionHelper* permission_helper,
                         const ExtensionId& extension_id,
                         base::DictValue& details);

}  // namespace extensions

#endif  // EXTENSIONS_BROWSER_API_WEB_REQUEST_FIREFOX_FROM_CACHE_H_
