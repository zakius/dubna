// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef THIRD_PARTY_BLINK_RENDERER_PLATFORM_WEBORIGIN_FIREFOX_ADD_ONS_H_
#define THIRD_PARTY_BLINK_RENDERER_PLATFORM_WEBORIGIN_FIREFOX_ADD_ONS_H_

#include "third_party/blink/renderer/platform/platform_export.h"
#include "third_party/blink/renderer/platform/wtf/text/wtf_string.h"

namespace blink {

class KURL;
class SecurityOrigin;

// The Firefox add-ons loaded in this process. Any thread may ask.
PLATFORM_EXPORT void RememberFirefoxAddOn(const String& id);
PLATFORM_EXPORT bool IsFirefoxAddOn(const String& id);

// The address a load of `url` is really for: see url::ResolveFirefoxURL().
PLATFORM_EXPORT KURL ResolveFirefoxURL(const KURL& url);

// The same for what a document or worker of `client` loads or goes to. In a
// Chrome extension's own ones moz-extension: stays the unknown scheme it is in
// Chromium, since that is how a script tells that it doesn't run in Firefox.
PLATFORM_EXPORT KURL ResolveFirefoxURL(const KURL& url,
                                       const SecurityOrigin& client);

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_PLATFORM_WEBORIGIN_FIREFOX_ADD_ONS_H_
