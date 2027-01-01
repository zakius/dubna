// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_MESSAGING_FIREFOX_NATIVE_HOST_EXIT_H_
#define CHROME_BROWSER_EXTENSIONS_API_MESSAGING_FIREFOX_NATIVE_HOST_EXIT_H_

#include "base/process/process.h"

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): ends a Firefox add-on's
// native application once its port has closed. As in Firefox
// (NativeMessaging.sys.mjs), the application has three seconds to exit after
// the end of its input, then it is killed, and the browser doesn't quit before
// that. Chromium's own delayed kill ends with the browser, so an application
// that ignores the end of its input outlived it.
void EndFirefoxNativeHost(base::Process process);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_MESSAGING_FIREFOX_NATIVE_HOST_EXIT_H_
