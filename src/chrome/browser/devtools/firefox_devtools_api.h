// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_DEVTOOLS_FIREFOX_DEVTOOLS_API_H_
#define CHROME_BROWSER_DEVTOOLS_FIREFOX_DEVTOOLS_API_H_

#include <string_view>

class GURL;
class Profile;

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): Chromium's DevTools runs
// a script in each of an add-on's pages in it (the devtools page, panels and
// sidebars) that makes chrome.devtools, which is browser.devtools too. This is
// a script to run right after it, which gives the API Firefox's forms where
// the two differ. Empty when the page at `url` isn't a Firefox add-on's.
std::string_view FirefoxDevToolsApiScript(Profile* profile, const GURL& url);

}  // namespace extensions

#endif  // CHROME_BROWSER_DEVTOOLS_FIREFOX_DEVTOOLS_API_H_
