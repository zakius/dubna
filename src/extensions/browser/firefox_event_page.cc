// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/firefox_event_page.h"

#include <memory>

#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/memory/scoped_refptr.h"
#include "content/public/browser/browser_context.h"
#include "extensions/browser/event_router.h"
#include "extensions/browser/extension_event_histogram_value.h"
#include "extensions/browser/extensions_browser_client.h"
#include "extensions/browser/process_manager.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/manifest_handlers/background_info.h"

namespace extensions {

namespace {

// Only the regular profile's manager: Firefox runs one background page per
// add-on, none for private browsing.
bool IsFirefoxEventPage(ProcessManager& manager, const Extension& extension) {
  return IsFirefoxAddOn(extension) &&
         BackgroundInfo::HasLazyBackgroundPage(&extension) &&
         !manager.browser_context()->IsOffTheRecord();
}

}  // namespace

void StartFirefoxEventPageOnLoad(ProcessManager& manager,
                                 const Extension& extension) {
  if (!IsFirefoxEventPage(manager, extension)) {
    return;
  }
  // Not ProcessManager::CreateBackgroundHost(): the lazy background queue
  // CHECKs that an event page loads only for a pending task, and holds a
  // keepalive until the page has loaded, whose release starts the idle timer.
  manager.WakeEventPage(extension.id(), base::DoNothing());
}

void StartFirefoxEventPageAtStartup(ProcessManager& manager,
                                    const Extension& extension) {
  if (!IsFirefoxEventPage(manager, extension)) {
    return;
  }
  EventRouter* router = EventRouter::Get(manager.browser_context());
  if (!router || router->HasRegisteredEvents(extension.id())) {
    return;
  }
  // As in StartFirefoxEventPageOnLoad(). runtime.onStartup goes out at once
  // after this, to the lazy listeners only, which this page has none of, so
  // it goes to the page once it has loaded, as Firefox's does.
  content::BrowserContext* context = manager.browser_context();
  manager.WakeEventPage(
      extension.id(),
      base::BindOnce(
          [](content::BrowserContext* context, const ExtensionId& extension_id,
             bool loaded) {
            if (!loaded ||
                !ExtensionsBrowserClient::Get()->IsValidContext(context)) {
              return;
            }
            EventRouter::Get(context)->DispatchEventToExtension(
                extension_id,
                std::make_unique<Event>(events::RUNTIME_ON_STARTUP,
                                        "runtime.onStartup",
                                        base::MakeRefCounted<EventArgs>()));
          },
          context, extension.id()));
}

}  // namespace extensions
