// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_FIREFOX_EVENT_PAGE_H_
#define EXTENSIONS_BROWSER_FIREFOX_EVENT_PAGE_H_

#include <optional>
#include <string>

#include "base/memory/raw_ptr.h"
#include "base/time/time.h"
#include "content/public/common/child_process_id.h"
#include "extensions/common/extension_id.h"
#include "extensions/common/mojom/view_type.mojom.h"

namespace content {
class BrowserContext;
class RenderFrameHost;
}  // namespace content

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

// Below: when Firefox suspends an idle event page (ext-backgroundPage.js).
// Chromium's keepalives stay, except for an open tab of the add-on and an open
// runtime.Port, which don't keep Firefox's event page alive. A native
// messaging port does, in Firefox too. firefox_event_page_idle.h has the
// listeners' pending promises.

// Whether `extension` is a Firefox add-on with an event page. False for null.
bool HasFirefoxEventPage(const Extension* extension);

// The process that the event page of `extension_id` runs in, if that is a
// Firefox add-on's and runs. `loading`: an event that comes now waits until the
// page has loaded.
struct FirefoxEventPageProcess {
  content::ChildProcessId id;
  bool loading = false;
};
std::optional<FirefoxEventPageProcess> GetFirefoxEventPageProcess(
    content::BrowserContext* context,
    const ExtensionId& extension_id);

// A request that goes to the event page of `extension_id` cancels its suspend,
// as any event does in Firefox. The caller knows that the add-on has one.
void CancelFirefoxSuspendForRequest(content::BrowserContext* context,
                                    const ExtensionId& extension_id);

// Keeps the event page of a Firefox add-on alive while it exists.
class FirefoxEventPageKeepalive {
 public:
  // `what` tells it from others in ProcessManager's list of activities.
  FirefoxEventPageKeepalive(content::BrowserContext* context,
                            const Extension& extension,
                            std::string what);
  FirefoxEventPageKeepalive(const FirefoxEventPageKeepalive&) = delete;
  FirefoxEventPageKeepalive& operator=(const FirefoxEventPageKeepalive&) =
      delete;
  ~FirefoxEventPageKeepalive();

 private:
  raw_ptr<content::BrowserContext> context_;
  const ExtensionId extension_id_;
  const std::string what_;
};

// Whether a view of `view_type` may stay open while the event page of
// `extension` suspends: a Firefox add-on's tab. Chromium keeps the page alive
// for it, and closes the views that are left when the page closes.
bool OutlivesFirefoxEventPage(const Extension& extension,
                              mojom::ViewType view_type);

// How long the event page of `extension_id` is idle before it suspends:
// Firefox's 30 seconds (extensions.background.idle.timeout) for a Firefox
// add-on, `chromium_time` for any other extension. Chromium's 10 seconds are
// too short without the keepalives above: an add-on that sends a message on
// its port every 20 seconds keeps its page in Firefox.
// --firefox-event-page-idle-time=<milliseconds> sets it for tests.
base::TimeDelta EventPageIdleTime(ProcessManager& manager,
                                  const ExtensionId& extension_id,
                                  base::TimeDelta chromium_time);

// A message on a runtime.Port cancels the suspend of a Firefox add-on's event
// page when one of the add-on's own pages gets it, `receiver`, as any event in
// them does in Firefox. In a content script it doesn't: an event page that
// says goodbye to its content scripts in runtime.onSuspend still suspends.
void CancelFirefoxSuspendForPortMessage(ProcessManager& manager,
                                        const ExtensionId& extension_id,
                                        content::RenderFrameHost* receiver);

// Whether `source`, which sends a message or connects to `extension`, is the
// add-on's own event page while it suspends, with no other page of the add-on
// open. Nobody gets that message, so it doesn't cancel the suspend; otherwise
// an event page that sends one in runtime.onSuspend would never stop.
bool IsFirefoxEventPageSuspendingAlone(ProcessManager& manager,
                                       const Extension& extension,
                                       content::RenderFrameHost* source);

}  // namespace extensions

#endif  // EXTENSIONS_BROWSER_FIREFOX_EVENT_PAGE_H_
