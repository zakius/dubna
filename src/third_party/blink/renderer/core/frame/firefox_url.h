// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_FIREFOX_URL_H_
#define THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_FIREFOX_URL_H_

#include "third_party/blink/renderer/core/core_export.h"
#include "third_party/blink/renderer/platform/wtf/text/wtf_string.h"

namespace blink {
class Document;

// Only at the script boundary. Keep KURL, SecurityOrigin, permission checks,
// network requests and cache keys in Chromium's real scheme.
CORE_EXPORT String FirefoxURLForScript(const String& url);
CORE_EXPORT String FirefoxURLForLoad(const String& url);
String FirefoxPostMessageTarget(const String& origin);

String FirefoxStyleURL(const String& url,
                       const String& injected_by,
                       const Document* document);

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_FIREFOX_URL_H_
