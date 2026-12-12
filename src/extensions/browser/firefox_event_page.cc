// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/firefox_event_page.h"

#include "base/functional/callback_helpers.h"
#include "content/public/browser/browser_context.h"
#include "extensions/browser/process_manager.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/manifest_handlers/background_info.h"

namespace extensions {

void StartFirefoxEventPageOnLoad(ProcessManager& manager,
                                 const Extension& extension) {
  // Only the regular profile's manager: Firefox runs one background page per
  // add-on, none for private browsing.
  if (!IsFirefoxAddOn(extension) ||
      !BackgroundInfo::HasLazyBackgroundPage(&extension) ||
      manager.browser_context()->IsOffTheRecord()) {
    return;
  }
  // Not ProcessManager::CreateBackgroundHost(): the lazy background queue
  // CHECKs that an event page loads only for a pending task, and holds a
  // keepalive until the page has loaded, whose release starts the idle timer.
  manager.WakeEventPage(extension.id(), base::DoNothing());
}

}  // namespace extensions
