// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/firefox_page_window.h"

#include "chrome/browser/extensions/chrome_extension_web_contents_observer.h"
#include "chrome/browser/extensions/window_controller.h"
#include "chrome/browser/profiles/profile.h"
#include "content/public/browser/web_contents.h"
#include "extensions/browser/extension_function_dispatcher.h"
#include "extensions/browser/extension_util.h"
#include "extensions/common/extension.h"

namespace extensions {

FirefoxPageWindow ChromeExtensionWebContentsObserver::GetFirefoxPageWindow(
    const Extension& extension) {
  const WindowController* window = dispatcher()->GetExtensionWindowController();
  if (!window) {
    return FirefoxPageWindow();
  }
  // A page of the private profile reaches only add-ons that may see it. The
  // popup of a "spanning" add-on in a private window is a page of the normal
  // profile, and its messages reach every add-on.
  content::BrowserContext* page_context = web_contents()->GetBrowserContext();
  if (window->profile() != page_context &&
      !util::CanCrossIncognito(&extension, page_context)) {
    return FirefoxPageWindow();
  }
  return {.window_id = window->GetWindowId(),
          .incognito = window->profile()->IsOffTheRecord()};
}

}  // namespace extensions
