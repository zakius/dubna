// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_FIREFOX_OPTIONS_NAVIGATION_THROTTLE_H_
#define CHROME_BROWSER_EXTENSIONS_FIREFOX_OPTIONS_NAVIGATION_THROTTLE_H_

#include "content/public/browser/navigation_throttle.h"

namespace content {
class NavigationThrottleRegistry;
}

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): a website that an add-on's
// options page goes to, by a link most of all, opens in a new tab, as in
// Firefox, when chrome://extensions shows the page in its dialog. The dialog
// can't show a website: Chromium ends the add-on's process
// (ExtensionOptionsGuest::DidFinishNavigation()). A link with a target opens a
// tab there already.
class FirefoxOptionsNavigationThrottle : public content::NavigationThrottle {
 public:
  // Adds the throttle for a navigation of a Firefox add-on's options page in
  // the dialog.
  static void MaybeCreateAndAdd(content::NavigationThrottleRegistry& registry);

  explicit FirefoxOptionsNavigationThrottle(
      content::NavigationThrottleRegistry& registry);
  FirefoxOptionsNavigationThrottle(const FirefoxOptionsNavigationThrottle&) =
      delete;
  FirefoxOptionsNavigationThrottle& operator=(
      const FirefoxOptionsNavigationThrottle&) = delete;
  ~FirefoxOptionsNavigationThrottle() override;

  // content::NavigationThrottle:
  ThrottleCheckResult WillStartRequest() override;
  const char* GetNameForLogging() override;
};

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_FIREFOX_OPTIONS_NAVIGATION_THROTTLE_H_
