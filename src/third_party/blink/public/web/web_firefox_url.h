// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef THIRD_PARTY_BLINK_PUBLIC_WEB_WEB_FIREFOX_URL_H_
#define THIRD_PARTY_BLINK_PUBLIC_WEB_WEB_FIREFOX_URL_H_

#include "third_party/blink/public/platform/web_common.h"
#include "v8/include/v8-forward.h"

namespace blink {
class WebString;

// Installed by the extension renderer before any script runs. Each isolated
// world gets its own ID, even when several add-ons share a document.
BLINK_EXPORT void SetFirefoxURLContext(v8::Local<v8::Context> context,
                                       const WebString& id);

// Called when a Firefox add-on loads in this renderer, so that its documents'
// markup can resolve its own addresses before they have a script context.
// `content_scripts_load_own_files`: see ContentScriptsLoadOwnFiles()
// (//extensions/common/firefox_host_permissions.h).
BLINK_EXPORT void AddFirefoxAddOn(const WebString& id,
                                  bool content_scripts_load_own_files);
}  // namespace blink

#endif  // THIRD_PARTY_BLINK_PUBLIC_WEB_WEB_FIREFOX_URL_H_
