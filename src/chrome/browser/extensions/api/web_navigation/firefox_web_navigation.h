// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_WEB_NAVIGATION_FIREFOX_WEB_NAVIGATION_H_
#define CHROME_BROWSER_EXTENSIONS_API_WEB_NAVIGATION_FIREFOX_WEB_NAVIGATION_H_

class GURL;

namespace content {
class BrowserContext;
class NavigationHandle;
}  // namespace content

namespace extensions {

class Extension;
struct Event;

// Firefox add-ons (dubna's webextensions/README.md): Firefox's webNavigation
// knows the pages of add-ons, which Chromium's leaves out of most events and
// of getFrame() and getAllFrames(). Here a Firefox add-on gets them for its
// own pages. Another add-on's stay hidden, as Chromium hides them.

// Whether `url` is a page of a Firefox add-on that is on in `context`.
bool IsFirefoxAddOnPage(const GURL& url, content::BrowserContext* context);

// Whether `extension` is a Firefox add-on and `url` a page of it.
bool IsFirefoxAddOnsOwnPage(const Extension* extension, const GURL& url);

// If `url`, which `event` is about, is a page of a Firefox add-on, only that
// add-on gets the event.
void LimitToFirefoxAddOn(const GURL& url, Event& event);

// Gives Firefox add-ons Firefox's transition in `event`, the onCommitted, or a
// same-document event, of `navigation`:
//
// - "auto_bookmark" when a bookmark started it. Chromium has that transition
//   for the bookmark bar, but "link" for the bookmark manager and "typed" for
//   the address bar.
// - "reload" without "client_redirect" for a page that reloads itself.
// - "link" with "forward_back" for a page from the tab's history. Chromium
//   repeats the transition that first led there.
// - "client_redirect" also for a child frame's redirect.
void SetFirefoxTransition(content::NavigationHandle& navigation, Event& event);

// Remembers what SetFirefoxTransition() can't tell from a `navigation` that has
// committed: that it is a redirect by a child frame's page. For its start.
void RememberFirefoxClientRedirect(content::NavigationHandle& navigation);

// Remembers that the user picked a bookmark in the address bar for
// `navigation`. Unlike ChromeNavigationUIData's bookmark, this changes nothing
// but the transition that Firefox add-ons get.
void RememberFirefoxBookmark(content::NavigationHandle& navigation);

// Gives Firefox add-ons Firefox's text for `net_error` in `event`, the
// onErrorOccurred of the page at `url`: "Error code " and Gecko's number. Also
// does what LimitToFirefoxAddOn() does.
void SetFirefoxNavigationError(int net_error, const GURL& url, Event& event);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_WEB_NAVIGATION_FIREFOX_WEB_NAVIGATION_H_
