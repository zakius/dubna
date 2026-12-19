// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_BINDINGS_FIREFOX_PENDING_LISTENERS_H_
#define EXTENSIONS_RENDERER_BINDINGS_FIREFOX_PENDING_LISTENERS_H_

#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): the promises that event
// listeners returned and that haven't settled, such as an async listener's.
// They put an event page's suspend off (firefox_event_page_idle.h).

// Remembers `listener_result` when it is a promise and `context` is a Firefox
// add-on's.
void TrackFirefoxListenerResult(v8::Local<v8::Context> context,
                                v8::Local<v8::Value> listener_result);

// Whether a promise remembered in `context` is still pending. Forgets them
// all, since each puts the suspend off only once, as in Firefox.
bool TakePendingFirefoxListeners(v8::Isolate* isolate,
                                 v8::Local<v8::Context> context);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_BINDINGS_FIREFOX_PENDING_LISTENERS_H_
