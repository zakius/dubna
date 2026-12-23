// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_PREFERENCE_FIREFOX_HOME_PAGE_H_
#define CHROME_BROWSER_EXTENSIONS_API_PREFERENCE_FIREFOX_HOME_PAGE_H_

class GURL;

namespace extensions {

// The page that Android's Home button opens, by the user's choice, an
// extension's or enterprise policy's; empty when that is the new tab page.
// Java keeps it (HomepageManager), so Profile::GetHomePage() doesn't know it.
// Only on Android: tennessine defines it in its
// //chrome/browser/extension_homepage/android target.
GURL AndroidHomePage();

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_PREFERENCE_FIREFOX_HOME_PAGE_H_
