// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/firefox_background_crash.h"

#include <map>
#include <vector>

#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/location.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/web_contents.h"
#include "extensions/browser/event_router.h"
#include "extensions/browser/extension_host.h"
#include "extensions/browser/extension_host_registry.h"
#include "extensions/browser/process_manager.h"
#include "extensions/common/extension.h"
#include "extensions/common/extension_id.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/manifest_handlers/background_info.h"
#include "extensions/common/mojom/view_type.mojom.h"

namespace extensions {

namespace {

// Firefox's extensions.webextensions.crash.threshold and crash.timeframe: more
// crashes than this in the time, and Firefox stops starting backgrounds.
constexpr size_t kMostCrashes = 5;
constexpr base::TimeDelta kCrashTime = base::Seconds(30);

// Counts a crash of the add-on's background. Returns whether it crashes too
// often, and then counts anew, as Firefox does once the user has the add-ons
// start again.
bool CrashesTooOften(const ExtensionId& extension_id) {
  static base::NoDestructor<std::map<ExtensionId, std::vector<base::TimeTicks>>>
      all_crashes;
  std::vector<base::TimeTicks>& crashes = (*all_crashes)[extension_id];
  base::TimeTicks now = base::TimeTicks::Now();
  std::erase_if(crashes, [now](base::TimeTicks crash) {
    return now - crash >= kCrashTime;
  });
  crashes.push_back(now);
  if (crashes.size() <= kMostCrashes) {
    return false;
  }
  crashes.clear();
  return true;
}

void CloseCrashedHost(base::WeakPtr<content::WebContents> contents) {
  if (!contents) {
    return;
  }
  content::BrowserContext* context = contents->GetBrowserContext();
  ExtensionHost* crashed = nullptr;
  for (ExtensionHost* host :
       ExtensionHostRegistry::Get(context)->extension_hosts()) {
    if (host->host_contents() == contents.get()) {
      crashed = host;
      break;
    }
  }
  // Null once the add-on has unloaded, which closes the host too.
  if (!crashed || !crashed->extension()) {
    return;
  }
  scoped_refptr<const Extension> extension = crashed->extension();
  bool is_background = crashed->extension_host_type() ==
                       mojom::ViewType::kExtensionBackgroundPage;
  // Without its host, an event page is one that is suspended: the next event
  // for its lazy listeners starts it.
  crashed->Close();
  if (!is_background) {
    return;
  }
  ProcessManager* manager = ProcessManager::Get(context);
  if (BackgroundInfo::HasPersistentBackgroundPage(extension.get())) {
    manager->CreateBackgroundHost(
        extension.get(), BackgroundInfo::GetBackgroundURL(extension.get()));
  } else if (!EventRouter::Get(context)->HasRegisteredEvents(extension->id())) {
    // No event would ever start it, so Firefox does, as at the browser's start
    // (StartFirefoxEventPageAtStartup()).
    manager->WakeEventPage(extension->id(), base::DoNothing());
  }
}

}  // namespace

bool KeepFirefoxAddOnAfterCrash(ExtensionHost& host) {
  if (!IsFirefoxAddOn(*host.extension())) {
    return false;
  }
  if (host.extension_host_type() == mojom::ViewType::kExtensionBackgroundPage &&
      CrashesTooOften(host.extension_id())) {
    return false;
  }
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE,
      base::BindOnce(&CloseCrashedHost, host.host_contents()->GetWeakPtr()));
  return true;
}

}  // namespace extensions
