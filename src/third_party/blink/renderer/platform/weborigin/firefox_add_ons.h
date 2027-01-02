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
// `content_scripts_load_own_files`: see ContentScriptsLoadOwnFiles()
// (//extensions/common/firefox_host_permissions.h).
PLATFORM_EXPORT void RememberFirefoxAddOn(const String& id,
                                          bool content_scripts_load_own_files);
PLATFORM_EXPORT bool IsFirefoxAddOn(const String& id);
PLATFORM_EXPORT bool IsFirefoxAddOnOrigin(const SecurityOrigin& origin);

// Whether `url` is a file that a content script may load because it is its own
// add-on's, listed in web_accessible_resources or not. `world` is the origin of
// the script's isolated world, null for a page's script. The browser checks it
// again (extension_protocols.cc).
PLATFORM_EXPORT bool IsFirefoxContentScriptFile(const KURL& url,
                                                const SecurityOrigin* world);

// The same for what CSS loads. In Firefox an add-on's sheet loads its files
// with Manifest V3 too, where a content script's own requests need the list.
PLATFORM_EXPORT bool IsFirefoxStyleSheetFile(const KURL& url,
                                             const SecurityOrigin* world);

// The address a load of `url` is really for: see url::ResolveFirefoxURL().
PLATFORM_EXPORT KURL ResolveFirefoxURL(const KURL& url);

// The same for what a document or worker of `client` loads or goes to. In a
// Chrome extension's own ones moz-extension: stays the unknown scheme it is in
// Chromium, since that is how a script tells that it doesn't run in Firefox.
PLATFORM_EXPORT KURL ResolveFirefoxURL(const KURL& url,
                                       const SecurityOrigin& client);

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_PLATFORM_WEBORIGIN_FIREFOX_ADD_ONS_H_
