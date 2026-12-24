// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_API_WEB_REQUEST_FIREFOX_WEB_REQUEST_ERRORS_H_
#define EXTENSIONS_BROWSER_API_WEB_REQUEST_FIREFOX_WEB_REQUEST_ERRORS_H_

#include "base/values.h"
#include "extensions/common/extension_id.h"

namespace network {
struct ResourceRequest;
}  // namespace network

// Firefox add-ons (dubna's webextensions/README.md): the errors in webRequest's
// events as Firefox has them, and a streamed request body (fetch() with a
// ReadableStream), which can be neither read nor sent again.
namespace extensions {

class PermissionHelper;
struct WebRequestInfo;

// Whether the body of `request` is a stream.
bool HasStreamedBody(const network::ResourceRequest& request);

// Gives `details`, those of an event for `extension_id`, Firefox's errors if
// that is a Firefox add-on:
//
// - onErrorOccurred's error is Gecko's name for it ("NS_ERROR_ABORT"), or
//   Gecko's sentence for a certificate. An error that Gecko has no single
//   counterpart for keeps Chromium's name.
// - requestBody's error says that a streamed body can't be read.
//
// Chromium's network service reports a page that stops reading a response as
// ERR_FAILED (URLLoader::OnResponseBodyStreamConsumerClosed()), so with
// `has_response` that is an abort too.
void SetFirefoxWebRequestErrors(bool has_streamed_body,
                                bool has_response,
                                const PermissionHelper* permission_helper,
                                const ExtensionId& extension_id,
                                base::DictValue& details);

// Notes in `request` that `extension_id` redirects it before it is sent. A
// Firefox add-on can't do that to a streamed body: as in Firefox, the request
// then fails once it has the new URL (IsFirefoxRedirectRefused()). Returns
// whether the extension is a Firefox add-on.
bool NoteFirefoxRedirect(const PermissionHelper* permission_helper,
                         const ExtensionId& extension_id,
                         const WebRequestInfo& request);

// Whether the redirect that NoteFirefoxRedirect() noted in `request` fails.
bool IsFirefoxRedirectRefused(const WebRequestInfo& request);

}  // namespace extensions

#endif  // EXTENSIONS_BROWSER_API_WEB_REQUEST_FIREFOX_WEB_REQUEST_ERRORS_H_
