// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_IDENTITY_FIREFOX_IDENTITY_H_
#define CHROME_BROWSER_EXTENSIONS_API_IDENTITY_FIREFOX_IDENTITY_H_

#include "url/gurl.h"

namespace content {
class BrowserContext;
class NavigationHandle;
class NavigationThrottleRegistry;
class WebContents;
}

namespace extensions {
class Extension;

// Sets the one callback this flow can return, or gives the API error.
const char* InitFirefoxRedirect(content::BrowserContext* context,
                                const Extension& extension,
                                const GURL& provider,
                                GURL& callback);

void WatchFirefoxRedirect(content::WebContents& contents, const GURL& callback);
void AddFirefoxIdentityThrottle(content::NavigationThrottleRegistry& registry);
bool CaughtFirefoxRedirect(content::NavigationHandle& handle);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_IDENTITY_FIREFOX_IDENTITY_H_
