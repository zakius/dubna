// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_FIREFOX_EVENT_PAGE_IDLE_H_
#define EXTENSIONS_RENDERER_FIREFOX_EVENT_PAGE_IDLE_H_

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): an idle event page whose
// listener's promise is still pending gets one more idle time before it
// suspends, as Firefox's terminateBackground() does (ext-backgroundPage.js,
// the reason "listeners").
//
// Dispatcher::ShouldSuspend() calls this before it answers the browser that an
// event page in this process may suspend. The keepalive that this takes and
// releases reaches the browser before that answer: it starts the idle time
// again, and the browser then ignores the answer.
void PutOffFirefoxSuspendForPendingListeners();

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_FIREFOX_EVENT_PAGE_IDLE_H_
