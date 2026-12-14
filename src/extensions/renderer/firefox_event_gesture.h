// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_FIREFOX_EVENT_GESTURE_H_
#define EXTENSIONS_RENDERER_FIREFOX_EVENT_GESTURE_H_

#include "extensions/common/mojom/event_dispatcher.mojom-forward.h"

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): Firefox treats a call as
// user input only while the listeners of an input event run, as
// withHandlingUserInput() wraps them (ExtensionChild.sys.mjs), so a
// permissions.request() anywhere else rejects. Chromium gives the background
// page a transient user activation for such an event
// (Dispatcher::DispatchEvent()), and the bindings take it as each call's user
// gesture for as long as it lasts (kActivationLifespan, a minute): an event
// page that an action click woke still had it in its top-level code, which
// went on running after the event.
//
// Called once `params`'s event has run its listeners: consumes the
// activation that Dispatcher::DispatchEvent() gave a Firefox add-on's
// background page, as it does when the event is user input and
// `listened_in_background_page`. Other extensions keep Chromium's activation.
void EndFirefoxEventGesture(const mojom::DispatchEventParams& params,
                            bool listened_in_background_page);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_FIREFOX_EVENT_GESTURE_H_
