// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_FIREFOX_WEB_PAGE_HOST_H_
#define EXTENSIONS_BROWSER_FIREFOX_WEB_PAGE_HOST_H_

namespace content {
class NavigationHandle;
}

namespace extensions {

class ExtensionHost;

// Firefox add-ons (dubna's webextensions/README.md): the popup or sidebar of a
// Firefox add-on can show a web page (extensions/common/firefox_web_popup.h),
// but Chromium's ExtensionHost takes its page for the extension's own. For a
// web page:
//
// - the camera, microphone and screen are refused: Chromium would ask for them,
//   or allow them, in the add-on's name, and the popup can't ask in the site's;
// - a window opens only from a user gesture, since the popup has no popup
//   blocker, and as the site's, with its address, not as the add-on's;
// - the page may go to another site, as in a tab. Chromium keeps an extension's
//   popup on the extension's pages;
// - it doesn't wait for the add-on's background page;
// - media controls don't show the add-on's name.
//
// A crash of the page only closes the popup (firefox_background_crash.h). In a
// private window the page is in the private profile, even for an add-on whose
// own pages aren't (extension_view_host_factory.cc).

// Whether `host`, a Firefox add-on's, shows a page that isn't the add-on's own,
// or is about to load one first. So does a host whose page is already gone.
bool ShowsFirefoxWebPage(const ExtensionHost& host);

// Whether the page of `host` may navigate to another site. As in Firefox, the
// add-on's own page may in the sidebar, but not in a popup. From then on, all
// of the above holds for the sidebar too. Which links open a tab instead, in
// both: chrome/browser/extensions/firefox_sidebar_navigation_throttle.h.
bool MayGoToFirefoxWebPage(const ExtensionHost& host);

// Tells the renderer that the web page `navigation` commits is a Firefox
// add-on's popup, for its width (extensions/renderer/firefox_popup_width.h).
// Chromium tells only an extension's pages what view they are in. Call it for
// a popup's host.
void NotifyFirefoxWebPopup(ExtensionHost& host,
                           content::NavigationHandle& navigation);

}  // namespace extensions

#endif  // EXTENSIONS_BROWSER_FIREFOX_WEB_PAGE_HOST_H_
