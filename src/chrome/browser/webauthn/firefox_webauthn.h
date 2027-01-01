// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_WEBAUTHN_FIREFOX_WEBAUTHN_H_
#define CHROME_BROWSER_WEBAUTHN_FIREFOX_WEBAUTHN_H_

#include <optional>
#include <string>

namespace content {
class BrowserContext;
class RenderFrameHost;
}  // namespace content

namespace url {
class Origin;
}

// Firefox add-ons (dubna's webextensions/README.md): WebAuthn in an add-on's
// page, as in Firefox's WebAuthnUtil.cpp.

// Whether Firefox refuses a request of `caller_origin`, in `frame`, for
// `relying_party_id`, which Chromium may allow: an add-on's own host is no RP
// ID, and its page in a web page's frame gets no credentials.
bool IsFirefoxWebAuthnRefused(content::RenderFrameHost& frame,
                              const url::Origin& caller_origin,
                              const std::string& relying_party_id);

// The origin in the client data of a request of `caller_origin`, for a Firefox
// add-on: moz-extension:// and a hash of its Gecko ID, which is the same in
// every installation, so a site can expect it.
std::optional<std::string> FirefoxWebAuthnOrigin(
    content::BrowserContext* context,
    const url::Origin& caller_origin);

#endif  // CHROME_BROWSER_WEBAUTHN_FIREFOX_WEBAUTHN_H_
