// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_FIREFOX_PAGE_WINDOW_H_
#define EXTENSIONS_BROWSER_FIREFOX_PAGE_WINDOW_H_

#include <optional>

#include "base/values.h"

namespace content {
class RenderFrameHost;
class WebContents;
}  // namespace content

namespace extensions {

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): Firefox gives the window
// of an add-on's popup or sidebar, which is in no tab, in a message's
// sender.windowId and in runtime.getContexts(). Chromium has no window for
// them there.

// The browser window that shows a popup or sidebar.
struct FirefoxPageWindow {
  int window_id = -1;
  // Whether it is a private window. The popup of a "spanning" add-on is a page
  // of the normal profile there too, so the page itself doesn't tell.
  bool incognito = false;
};

// The window of the page in `web_contents`, as `extension` may know it: no
// window for a background page, nor for a private window that the add-on may
// not see. That can happen with another add-on's message.
FirefoxPageWindow GetFirefoxPageWindow(content::WebContents& web_contents,
                                       const Extension& extension);

// What a message to `extension` from a popup or sidebar has in place of the
// sender's tab: a dictionary with only its windowId, which the renderer turns
// into sender.windowId (firefox_message_target.h). None without a window.
std::optional<base::DictValue> FirefoxSenderWindow(
    content::WebContents& web_contents,
    const Extension& extension);

// The contents that `host` belongs to for Firefox's APIs. An options page that
// chrome://extensions shows in a dialog has contents of its own; it is the
// page of that tab, as in Firefox's about:addons.
content::WebContents* FirefoxPageContents(content::RenderFrameHost& host);

}  // namespace extensions

#endif  // EXTENSIONS_BROWSER_FIREFOX_PAGE_WINDOW_H_
