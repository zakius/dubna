// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_FIREFOX_PAGE_OVERRIDES_H_
#define CHROME_BROWSER_EXTENSIONS_FIREFOX_PAGE_OVERRIDES_H_

#include <optional>

class GURL;
class Profile;

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): the home page and the new
// tab page that a Firefox add-on brings.

// The home page of the private windows of `profile`, while a Firefox add-on has
// set the regular windows'; none otherwise. As in Firefox, it is the add-on's
// only when the user allows the add-on in private windows. Chromium opens a
// page of an extension in a private tab only for one in split mode, so any
// other such home page is the new tab page there.
std::optional<GURL> FirefoxPrivateHomePage(Profile& profile);

// The home page that a new window of `profile` opens, as in Firefox: a Firefox
// add-on's, once the user chose to keep it. Empty for the new tab page, which
// private windows always open.
GURL FirefoxNewWindowPage(Profile& profile);

// Whether the home page of `profile` is a Firefox add-on's.
bool HasFirefoxHomePage(Profile& profile);

// Whether the new tab page of `profile` is a Firefox add-on's.
bool HasFirefoxNewTabPage(Profile& profile);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_FIREFOX_PAGE_OVERRIDES_H_
