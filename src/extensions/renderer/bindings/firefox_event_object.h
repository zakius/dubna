// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_BINDINGS_FIREFOX_EVENT_OBJECT_H_
#define EXTENSIONS_RENDERER_BINDINGS_FIREFOX_EVENT_OBJECT_H_

#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace extensions {

class EventEmitter;

// Firefox add-ons (dubna's webextensions/README.md): browser.tabs.onUpdated
// and chrome.tabs.onUpdated are two objects of one event in a Firefox add-on's
// page (firefox_browser_object.h). A listener added through one can be removed
// through the other, and a function set on one leaves the other alone.
//
// Returns another object for `emitter`, which has one already, in `context`.
// Its methods are `emitter`'s own, so both share its listeners.
v8::Local<v8::Object> CreateFirefoxEventObject(v8::Local<v8::Context> context,
                                               EventEmitter& emitter);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_BINDINGS_FIREFOX_EVENT_OBJECT_H_
