// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/webauthn/firefox_webauthn.h"

#include <stdint.h>

#include "base/strings/strcat.h"
#include "content/public/browser/render_frame_host.h"
#include "crypto/hash.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/browser/firefox_native_manifests.h"
#include "extensions/common/constants.h"
#include "extensions/common/extension.h"
#include "extensions/common/extension_set.h"
#include "extensions/common/firefox_add_on.h"
#include "url/firefox_url.h"
#include "url/origin.h"
#include "url/url_constants.h"

namespace {

// The enabled Firefox add-on of `origin`, or null.
const extensions::Extension* FindFirefoxAddOn(content::BrowserContext* context,
                                              const url::Origin& origin) {
  if (origin.scheme() != extensions::kExtensionScheme) {
    return nullptr;
  }
  const extensions::Extension* add_on =
      extensions::ExtensionRegistry::Get(context)->enabled_extensions().GetByID(
          origin.host());
  return add_on && extensions::IsFirefoxAddOn(*add_on) ? add_on : nullptr;
}

}  // namespace

bool IsFirefoxWebAuthnRefused(content::RenderFrameHost& frame,
                              const url::Origin& caller_origin,
                              const std::string& relying_party_id) {
  if (!FindFirefoxAddOn(frame.GetBrowserContext(), caller_origin)) {
    return false;
  }
  if (relying_party_id == caller_origin.host()) {
    return true;
  }
  for (content::RenderFrameHost* parent = frame.GetParent(); parent;
       parent = parent->GetParent()) {
    if (!parent->GetLastCommittedOrigin().IsSameOriginWith(caller_origin)) {
      return true;
    }
  }
  return false;
}

std::optional<std::string> FirefoxWebAuthnOrigin(
    content::BrowserContext* context,
    const url::Origin& caller_origin) {
  const extensions::Extension* add_on =
      FindFirefoxAddOn(context, caller_origin);
  // One from an unsigned .xpi may have another add-on's ID, and doesn't get
  // that add-on's origin.
  const std::string gecko_id =
      add_on ? extensions::OwnGeckoId(*add_on) : std::string();
  if (gecko_id.empty()) {
    return std::nullopt;
  }
  std::string origin =
      base::StrCat({url::kFirefoxAddOnScheme, url::kStandardSchemeSeparator});
  // Hexadecimal, with the digits a to p.
  for (uint8_t byte : crypto::hash::Sha256(gecko_id)) {
    origin.push_back('a' + (byte >> 4));
    origin.push_back('a' + (byte & 0xf));
  }
  return origin;
}
