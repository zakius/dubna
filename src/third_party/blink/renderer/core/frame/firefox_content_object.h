// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_FIREFOX_CONTENT_OBJECT_H_
#define THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_FIREFOX_CONTENT_OBJECT_H_

#include "third_party/blink/renderer/core/core_export.h"

namespace blink {

// Whether the fetch(), XMLHttpRequest or WebSocket that starts right now comes
// from a Firefox add-on's `content` (web_firefox_content_object.h). Such a
// request belongs to the page's world, not to the calling script's. That only
// ever takes rights away from the script. False for every other script.
CORE_EXPORT bool IsFirefoxPageRequest();

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_FIREFOX_CONTENT_OBJECT_H_
