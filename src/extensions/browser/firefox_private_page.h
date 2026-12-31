// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_FIREFOX_PRIVATE_PAGE_H_
#define EXTENSIONS_BROWSER_FIREFOX_PRIVATE_PAGE_H_

class GURL;

namespace content {
class BrowserContext;
class RenderFrameHost;
class WebContents;
}  // namespace content

namespace extensions {

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): in Firefox, an add-on's
// pages in a private window are private pages, and the one background is not.
//
// A tab is a page of the private profile, where Chromium's "spanning" mode has
// only an extension's frames in websites: its storage and cookies go with the
// private windows, and messages and the APIs join it to the background.
//
// A popup or sidebar is a page of the normal profile, in one process with the
// background, as in Chromium, so it is marked, and gets Firefox's answers where
// the page's own profile and process would give wrong ones:
// extension.inIncognitoContext, getViews() and getBackgroundPage()
// (extensions/renderer/firefox_views.h), and the cookie store that the cookies
// API uses without a storeId (firefox_cookie_stores.h).

// Marks the popup or sidebar in `web_contents`, before it loads.
void MarkFirefoxPrivatePage(content::WebContents& web_contents);

// Whether `frame` is an add-on's frame in a marked page. Not a frame of
// another add-on that the user didn't allow in private windows. `frame` may be
// null, as for a service worker.
bool IsFirefoxPrivatePage(content::RenderFrameHost* frame);

// Whether `url`, a page of `extension`'s own, opens in tabs of private windows:
// for an add-on that the user allows there. `extension` may be null.
bool OpensInFirefoxPrivateTab(const Extension* extension,
                              const GURL& url,
                              content::BrowserContext* context);

// The private profile, if the add-on's pages there belong with those of the
// normal profile, and null for every other extension.
content::BrowserContext* GetFirefoxPrivateProfile(
    const Extension& extension,
    content::BrowserContext* context);

}  // namespace extensions

#endif  // EXTENSIONS_BROWSER_FIREFOX_PRIVATE_PAGE_H_
