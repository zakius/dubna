// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_BINDINGS_FIREFOX_ACTION_TAB_IDS_H_
#define EXTENSIONS_RENDERER_BINDINGS_FIREFOX_ACTION_TAB_IDS_H_

#include <string_view>

#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace gin {
class Arguments;
}

namespace extensions {

class APIRequestHandler;
class APISignature;

// Firefox add-ons (dubna's webextensions/README.md): Firefox's schemas take
// any safe integer where an integer goes (Schemas.sys.mjs), and an action's
// call looks its tab up (ExtensionActions.sys.mjs), which refuses an ID that
// no tab has: "Invalid tab ID: <id>". Chromium's tab IDs are 32-bit, and its
// renderer refuses a larger number as no integer before the browser sees it,
// so no ID over 32 bits reaches the browser's own "Invalid tab ID" text
// (firefox_function_errors.h).
//
// When a Firefox add-on's call of `method` ("browserAction.enable") in
// `context`, in the action, browserAction, pageAction or sidebarAction
// namespace, has such a tab ID, `arguments`' first or its tabId, this answers
// the call of `call` with Firefox's error, as a rejected promise or
// runtime.lastError, and returns true. Else the call goes on as Chromium's.
bool RefuseFirefoxActionTabId(v8::Local<v8::Context> context,
                              std::string_view method,
                              const APISignature& signature,
                              const v8::LocalVector<v8::Value>& arguments,
                              APIRequestHandler& request_handler,
                              gin::Arguments& call);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_BINDINGS_FIREFOX_ACTION_TAB_IDS_H_
