// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_MESSAGING_FIREFOX_NATIVE_MESSAGE_ERROR_H_
#define CHROME_BROWSER_EXTENSIONS_API_MESSAGING_FIREFOX_NATIVE_MESSAGE_ERROR_H_

#include <stddef.h>

#include <string>

#include "extensions/common/extension_id.h"

namespace content {
class BrowserContext;
}

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): runtime.connectNative()
// and sendNativeMessage() fail with Firefox's errors (NativeMessaging.sys.mjs),
// which tell an application that isn't installed from other failures.
// NativeMessageProcessHost closes the port with them.

// Whether the extension `id` gets them: a Firefox add-on. Runs on the UI
// thread.
bool HasFirefoxNativeMessageErrors(content::BrowserContext* context,
                                   const ExtensionId& id);

// Firefox's error for `error`, one of NativeMessageHost's, from the native
// application `application`:
//
// - No application of that name, one that doesn't allow the add-on, or a name
//   Chromium doesn't take: the same error, so that the add-on can't learn of
//   an application that isn't for it.
// - An application that doesn't start: "An unexpected error occurred",
//   Firefox's text for its internal errors.
// - A failed read or write: the application's exit. Firefox's pipes close on
//   any error, and it takes a closed pipe for a normal end.
//
// Any other error stays as it is.
std::string FirefoxNativeMessageError(const std::string& error,
                                      const std::string& application);

// Firefox's error for an application's message of `size` bytes, over `limit`.
std::string FirefoxNativeMessageTooBigError(size_t size, size_t limit);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_MESSAGING_FIREFOX_NATIVE_MESSAGE_ERROR_H_
