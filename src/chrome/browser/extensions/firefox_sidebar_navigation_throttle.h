// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_FIREFOX_SIDEBAR_NAVIGATION_THROTTLE_H_
#define CHROME_BROWSER_EXTENSIONS_FIREFOX_SIDEBAR_NAVIGATION_THROTTLE_H_

#include "content/public/browser/navigation_throttle.h"

namespace content {
class NavigationThrottleRegistry;
}

namespace extensions {

class ExtensionHost;

// Firefox add-ons (dubna's webextensions/README.md): a Firefox add-on's sidebar
// can go to a website, as a browser of its own
// (extensions/browser/firefox_web_page_host.h). This decides where:
//
// - A link without a target that leads to another host opens a tab, and so
//   does one in a frame of the sidebar. A link to the same host, a form and a
//   location change stay in the sidebar (Firefox's
//   nsDocShell::ShouldOpenInBlankTarget()). An add-on's popup has this rule
//   too, and nothing else of this class.
// - In a private window, a website loads in the private profile, also when the
//   add-on's own page is in the normal one.
class FirefoxSidebarNavigationThrottle : public content::NavigationThrottle {
 public:
  // Adds the throttle for a navigation in a Firefox add-on's sidebar or popup.
  // Call it after ExtensionNavigationThrottle's, which blocks an add-on's page that a
  // website may not open.
  static void MaybeCreateAndAdd(content::NavigationThrottleRegistry& registry);

  explicit FirefoxSidebarNavigationThrottle(
      content::NavigationThrottleRegistry& registry);
  FirefoxSidebarNavigationThrottle(const FirefoxSidebarNavigationThrottle&) =
      delete;
  FirefoxSidebarNavigationThrottle& operator=(
      const FirefoxSidebarNavigationThrottle&) = delete;
  ~FirefoxSidebarNavigationThrottle() override;

  // content::NavigationThrottle:
  ThrottleCheckResult WillStartRequest() override;
  ThrottleCheckResult WillRedirectRequest() override;
  const char* GetNameForLogging() override;

 private:
  void OpenTab(const ExtensionHost& host);
  ThrottleCheckResult CheckProfile(ExtensionHost& host);
};

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_FIREFOX_SIDEBAR_NAVIGATION_THROTTLE_H_
