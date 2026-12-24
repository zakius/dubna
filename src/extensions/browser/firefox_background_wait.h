// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_FIREFOX_BACKGROUND_WAIT_H_
#define EXTENSIONS_BROWSER_FIREFOX_BACKGROUND_WAIT_H_

namespace content {
class BrowserContext;
class RenderFrameHost;
}  // namespace content

namespace extensions {

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): whether a message or port
// to `extension` waits until its persistent background page has loaded. In
// Firefox the first messages of a restored tab's content script reach the
// listeners that the background page adds at the browser's start; Chromium
// makes a message wait for an event page or a service worker only, so a
// persistent page misses it. `source` is the frame that sends it, null for a
// worker. The background page's own messages don't wait: a page that awaits an
// answer while it loads would never finish.
//
// The wait ends as in Firefox when the page's document and its scripts have
// run, at DOMContentLoaded (ExtensionHost::DOMContentLoaded()). Chromium's
// first load, for which the messages to an event page wait too, also takes in
// the page's images and frames, and one that never finishes would hold every
// message. A page that can't load ends the wait with its error page.
bool WaitsForFirefoxBackground(content::BrowserContext* context,
                               const Extension& extension,
                               content::RenderFrameHost* source);

}  // namespace extensions

#endif  // EXTENSIONS_BROWSER_FIREFOX_BACKGROUND_WAIT_H_
