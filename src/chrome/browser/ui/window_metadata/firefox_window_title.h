// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_UI_WINDOW_METADATA_FIREFOX_WINDOW_TITLE_H_
#define CHROME_BROWSER_UI_WINDOW_METADATA_FIREFOX_WINDOW_TITLE_H_

#include <string>

class BrowserWindowInterface;

namespace content {
class WebContents;
}

// Firefox add-ons (dubna's webextensions/README.md): the title that `window`
// shows for `title`, its title in Chromium with `contents` as its active tab:
//
// - A popup window at a page of a Firefox add-on names the add-on first, so
//   that the page's own title can't pass for another program's. Firefox names
//   it there too (tabbrowser.js).
// - `preface`, the titlePreface of windows.create() and windows.update(),
//   comes before everything.
//
// `contents` is null while the window has no tab.
std::u16string FirefoxWindowTitle(const BrowserWindowInterface& window,
                                  content::WebContents* contents,
                                  const std::u16string& preface,
                                  const std::u16string& title);

#endif  // CHROME_BROWSER_UI_WINDOW_METADATA_FIREFOX_WINDOW_TITLE_H_
