// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_FIREFOX_EVENT_PAGE_H_
#define EXTENSIONS_BROWSER_FIREFOX_EVENT_PAGE_H_

namespace extensions {

class Extension;
class ProcessManager;

// Firefox add-ons (dubna's webextensions/README.md): Firefox starts an event
// page at once when the add-on loads for any reason but the browser's start
// (APP_STARTUP): install, update, enable and reload. An add-on that sets
// itself up in the page's top-level code relies on that. Chromium starts an
// event page only for an event.
//
// `manager` calls this when `extension` loads after the extension system is
// ready, that is after the browser's start; at the start, events wake the
// page, as Firefox's primed listeners do (but see
// StartFirefoxEventPageAtStartup()). An unpacked add-on that
// --load-extension names installs again at every start, after the system is
// ready, so its page starts then, as runtime.onInstalled already starts it.
// For a Firefox add-on's event page (firefox_background.h), this starts the
// page through the lazy background queue, so it idles out as one an event
// woke. A persistent page already starts on load.
void StartFirefoxEventPageOnLoad(ProcessManager& manager,
                                 const Extension& extension);

// At the browser's start, Firefox starts an event page that has no primed
// listeners (ext-backgroundPage.js's primeBackground()): nothing else would
// ever run it. Here that is an event page with no lazy listeners in the
// event router's prefs, such as one installed while it was a persistent page,
// which registers none, or one that only runs top-level code. Once the page
// has loaded, it gets runtime.onStartup, which Chromium sends only to lazy
// listeners when the page isn't running. `manager` calls
// this for each enabled extension as it creates the startup background hosts.
void StartFirefoxEventPageAtStartup(ProcessManager& manager,
                                    const Extension& extension);

}  // namespace extensions

#endif  // EXTENSIONS_BROWSER_FIREFOX_EVENT_PAGE_H_
