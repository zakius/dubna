// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_FIREFOX_PRIVATE_PAGE_H_
#define EXTENSIONS_BROWSER_FIREFOX_PRIVATE_PAGE_H_

namespace content {
class RenderFrameHost;
class WebContents;
}  // namespace content

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): in Firefox, an add-on's
// popup or sidebar in a private window is a private page. Here it is a page of
// the normal profile, in one process with the background (Chromium's "spanning"
// mode), so it is marked, and gets Firefox's answers where the page's own
// profile and process would give wrong ones: extension.inIncognitoContext,
// getViews() and getBackgroundPage() (extensions/renderer/firefox_views.h), and
// the cookie store that the cookies API uses without a storeId
// (firefox_cookie_stores.h).

// Marks the popup or sidebar in `web_contents`, before it loads.
void MarkFirefoxPrivatePage(content::WebContents& web_contents);

// Whether `frame` is an add-on's frame in a marked page. Not a frame of
// another add-on that the user didn't allow in private windows. `frame` may be
// null, as for a service worker.
bool IsFirefoxPrivatePage(content::RenderFrameHost* frame);

}  // namespace extensions

#endif  // EXTENSIONS_BROWSER_FIREFOX_PRIVATE_PAGE_H_
