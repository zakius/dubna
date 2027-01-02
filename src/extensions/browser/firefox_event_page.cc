// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/firefox_event_page.h"

#include <memory>
#include <utility>

#include "base/command_line.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/memory/scoped_refptr.h"
#include "base/strings/string_number_conversions.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/render_process_host.h"
#include "extensions/browser/activity.h"
#include "extensions/browser/event_router.h"
#include "extensions/browser/extension_event_histogram_value.h"
#include "extensions/browser/extension_host.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/browser/extensions_browser_client.h"
#include "extensions/browser/process_manager.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/manifest_handlers/background_info.h"

namespace extensions {

namespace {

constexpr char kIdleTimeSwitch[] = "firefox-event-page-idle-time";

// Only the regular profile's manager: Firefox runs one background page per
// add-on, none for private browsing.
bool IsFirefoxEventPage(ProcessManager& manager, const Extension& extension) {
  return HasFirefoxEventPage(&extension) &&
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

bool HasFirefoxEventPage(const Extension* extension) {
  return extension && IsFirefoxAddOn(*extension) &&
         BackgroundInfo::HasLazyBackgroundPage(extension);
}

std::optional<FirefoxEventPageProcess> GetFirefoxEventPageProcess(
    content::BrowserContext* context,
    const ExtensionId& extension_id) {
  ExtensionHost* host =
      ProcessManager::Get(context)->GetBackgroundHostForExtension(extension_id);
  if (!host || !HasFirefoxEventPage(host->extension())) {
    return std::nullopt;
  }
  return FirefoxEventPageProcess{.id = host->render_process_host()->GetID(),
                                 .loading = !host->has_loaded_once()};
}

void CancelFirefoxSuspendForRequest(content::BrowserContext* context,
                                    const ExtensionId& extension_id) {
  ProcessManager* manager = ProcessManager::Get(context);
  if (!manager->IsBackgroundHostClosing(extension_id)) {
    return;
  }
  const Extension* extension =
      manager->GetBackgroundHostForExtension(extension_id)->extension();
  if (HasFirefoxEventPage(extension)) {
    manager->CancelSuspend(extension);
  }
}

FirefoxEventPageKeepalive::FirefoxEventPageKeepalive(
    content::BrowserContext* context,
    const Extension& extension,
    std::string what)
    : context_(context), extension_id_(extension.id()), what_(std::move(what)) {
  ProcessManager::Get(context)->IncrementLazyKeepaliveCount(
      &extension, Activity::PROCESS_MANAGER, what_);
}

FirefoxEventPageKeepalive::~FirefoxEventPageKeepalive() {
  if (!ExtensionsBrowserClient::Get()->IsValidContext(context_)) {
    return;
  }
  // Nothing to release for an add-on that is gone or a page that has closed.
  if (const Extension* extension =
          ExtensionRegistry::Get(context_)->enabled_extensions().GetByID(
              extension_id_)) {
    ProcessManager::Get(context_)->DecrementLazyKeepaliveCount(
        extension, Activity::PROCESS_MANAGER, what_);
  }
}

bool OutlivesFirefoxEventPage(const Extension& extension,
                              mojom::ViewType view_type) {
  return view_type == mojom::ViewType::kTabContents &&
         HasFirefoxEventPage(&extension);
}

base::TimeDelta EventPageIdleTime(ProcessManager& manager,
                                  const ExtensionId& extension_id,
                                  base::TimeDelta chromium_time) {
  if (!HasFirefoxEventPage(ExtensionRegistry::Get(manager.browser_context())
                               ->enabled_extensions()
                               .GetByID(extension_id))) {
    return chromium_time;
  }
  int milliseconds = 0;
  if (base::StringToInt(
          base::CommandLine::ForCurrentProcess()->GetSwitchValueASCII(
              kIdleTimeSwitch),
          &milliseconds)) {
    return base::Milliseconds(milliseconds);
  }
  return base::Seconds(30);
}

void CancelFirefoxSuspendForPortMessage(ProcessManager& manager,
                                        const ExtensionId& extension_id,
                                        content::RenderFrameHost* receiver) {
  if (!receiver || !manager.IsBackgroundHostClosing(extension_id) ||
      !manager.IsRenderFrameHostRegistered(receiver)) {
    return;
  }
  const Extension* extension =
      manager.GetBackgroundHostForExtension(extension_id)->extension();
  if (HasFirefoxEventPage(extension)) {
    manager.CancelSuspend(extension);
  }
}

bool IsFirefoxEventPageSuspendingAlone(ProcessManager& manager,
                                       const Extension& extension,
                                       content::RenderFrameHost* source) {
  if (!source || !HasFirefoxEventPage(&extension) ||
      !manager.IsBackgroundHostClosing(extension.id())) {
    return false;
  }
  return manager.GetBackgroundHostForRenderFrameHost(source) ==
             manager.GetBackgroundHostForExtension(extension.id()) &&
         manager.GetRenderFrameHostsForExtension(extension.id()).size() == 1;
}

}  // namespace extensions
