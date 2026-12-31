// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_API_WEB_REQUEST_FIREFOX_RESTRICTED_HEADERS_H_
#define EXTENSIONS_BROWSER_API_WEB_REQUEST_FIREFOX_RESTRICTED_HEADERS_H_

#include "extensions/browser/api/web_request/web_request_api_helpers.h"

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): takes out of `delta` the
// changes to response headers that Firefox refuses a Manifest V3 add-on
// (ResponseHeaderChanger in its WebRequest.sys.mjs). Those are the headers that
// keep sites apart: Cross-Origin-Embedder-Policy, -Opener-Policy and
// -Resource-Policy, X-Frame-Options and Access-Control-*. Such an add-on also
// only adds to the page's Content-Security-Policy, and can't loosen it.
void RemoveRestrictedHeaderChanges(
    extension_web_request_api_helpers::EventResponseDelta& delta);

}  // namespace extensions

#endif  // EXTENSIONS_BROWSER_API_WEB_REQUEST_FIREFOX_RESTRICTED_HEADERS_H_
