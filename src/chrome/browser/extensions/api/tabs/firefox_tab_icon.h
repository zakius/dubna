// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_TAB_ICON_H_
#define CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_TAB_ICON_H_

#include <string>

namespace content {
class NavigationEntry;
}  // namespace content

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): Firefox's tab.favIconUrl,
// a data: URL with the icon as a PNG, which add-ons keep to show a tab that
// isn't loaded. The icon's web address while the browser doesn't have the icon;
// tabs.onUpdated tells when it does.
std::string FirefoxTabIconUrl(content::NavigationEntry& entry);

// Whether the page's icon has another picture than the one an add-on got last:
// a site can change the picture behind the same address.
bool HasFirefoxTabIconChanged(content::NavigationEntry& entry);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_TAB_ICON_H_
