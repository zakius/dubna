// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef THIRD_PARTY_BLINK_PUBLIC_WEB_WEB_FIREFOX_CONTENT_OBJECT_H_
#define THIRD_PARTY_BLINK_PUBLIC_WEB_WEB_FIREFOX_CONTENT_OBJECT_H_

#include "third_party/blink/public/platform/web_common.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace blink {

// Gives a Firefox add-on's Manifest V2 content script the global `content`,
// whose fetch(), XMLHttpRequest and WebSocket make requests as the page makes
// them: without the add-on's hosts, and by the page's Content Security Policy.
// The script's own fetch(), XMLHttpRequest and WebSocket make the add-on's.
//
// `context` is the content script's new context, before any script ran in it.
// All of `content` belongs to that context: the page can't replace or see it.
BLINK_EXPORT void AddFirefoxContentObject(v8::Local<v8::Context> context);

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_PUBLIC_WEB_WEB_FIREFOX_CONTENT_OBJECT_H_
