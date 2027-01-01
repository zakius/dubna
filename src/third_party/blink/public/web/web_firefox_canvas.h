// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef THIRD_PARTY_BLINK_PUBLIC_WEB_WEB_FIREFOX_CANVAS_H_
#define THIRD_PARTY_BLINK_PUBLIC_WEB_WEB_FIREFOX_CANVAS_H_

#include "third_party/blink/public/platform/web_common.h"
#include "v8/include/v8-forward.h"

namespace blink {

// Firefox add-ons (dubna's webextensions/README.md): as in Firefox, a script of
// an add-on with <all_urls> can read a canvas that holds another site's image.
// Blink asks `may_read` with the calling script's context. The extension
// renderer sets it before the first add-on's script runs.
BLINK_EXPORT void SetFirefoxCanvasReader(
    bool (*may_read)(v8::Local<v8::Context> context));

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_PUBLIC_WEB_WEB_FIREFOX_CANVAS_H_
