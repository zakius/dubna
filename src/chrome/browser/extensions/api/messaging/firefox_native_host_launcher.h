// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_MESSAGING_FIREFOX_NATIVE_HOST_LAUNCHER_H_
#define CHROME_BROWSER_EXTENSIONS_API_MESSAGING_FIREFOX_NATIVE_HOST_LAUNCHER_H_

#include <memory>

#include "extensions/common/extension_id.h"

namespace content {
class BrowserContext;
}

namespace extensions {

class NativeProcessLauncher;

// Firefox add-ons (dubna's webextensions/README.md): runtime.connectNative()
// and sendNativeMessage() also start the native applications that are
// registered for Firefox, as Firefox does (NativeManifests.sys.mjs,
// NativeMessaging.sys.mjs).
//
// The result is a launcher for the extension `id`, which looks for an
// application in Firefox's places first, and runs `chromium_launcher` when none
// there is for this add-on. Firefox's come first because an application
// registered for both browsers reads its arguments: a Firefox add-on's expects
// those that Firefox gives, its manifest's path and the add-on's Gecko ID. One
// registered for Chromium, whose allowed_origins names the add-on, still
// starts, as no manifest of Firefox's names it.
//
// An application starts only when its manifest's allowed_extensions has the
// add-on's Gecko ID, so that ID has to be the add-on's own. It is when AMO
// signed it, or when the user loaded the add-on unpacked. Anyone can write any
// Gecko ID into an unsigned .xpi, so for one from there, and for every
// extension that isn't a Firefox add-on, the result is `chromium_launcher`
// itself. Without `allow_user_level_hosts`, a policy, only applications
// registered for all users start. Runs on the UI thread.
std::unique_ptr<NativeProcessLauncher> WithFirefoxNativeHosts(
    content::BrowserContext* context,
    const ExtensionId& id,
    bool allow_user_level_hosts,
    std::unique_ptr<NativeProcessLauncher> chromium_launcher);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_MESSAGING_FIREFOX_NATIVE_HOST_LAUNCHER_H_
