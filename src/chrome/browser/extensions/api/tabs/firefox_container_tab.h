// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_CONTAINER_TAB_H_
#define CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_CONTAINER_TAB_H_

#include <optional>
#include <string>
#include <vector>

#include "base/memory/weak_ptr.h"
#include "base/types/expected.h"
#include "chrome/common/extensions/api/tabs.h"

class GURL;
struct NavigateParams;

namespace content {
class BrowserContext;
class NavigationHandle;
class WebContents;
}  // namespace content

namespace extensions {

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): the cookieStoreId of
// tabs.create(), windows.create() and tabs.query() (firefox_cookie_store.h).
// A new tab with a container's cookieStoreId opens in that container, as the
// user's "Open in container" does (containers_tabs.h). The default and the
// private store are the window's own, so they only have to match it.

// The container that new tabs of `extension` open in for `cookie_store_id`,
// in a window of `context` that is private when `incognito` is: a
// container's id, or empty for the window's own store. Firefox's error when
// the add-on lacks the cookies permission, the store isn't one, or the window
// can't have it. Other extensions' bindings have no cookieStoreId to pass.
base::expected<std::string, std::string> FirefoxContainerForNewTabs(
    const Extension* extension,
    content::BrowserContext& context,
    bool incognito,
    const std::string& cookie_store_id);

// windows.create()'s cookieStoreId, for a new window of `context` that opens
// `urls`: the container of its tabs, as FirefoxContainerForNewTabs() gives
// it for windows.create()'s `incognito`. A window in a container opens the
// new tab page in it when `urls` is empty, so `urls` gets that page then.
// On Android, an error for a container.
base::expected<std::string, std::string> FirefoxContainerForNewWindow(
    const Extension* extension,
    content::BrowserContext& context,
    std::optional<bool> incognito,
    const std::string& cookie_store_id,
    std::vector<GURL>& urls);

// windows.create()'s cookieStoreId with a tabId: Firefox's error unless it is
// the cookie store of the tab, `contents`, which moves to the new window.
std::optional<std::string> FirefoxMovedTabCookieStoreError(
    const std::string& cookie_store_id,
    content::WebContents& contents);

// Navigate() for `params`, which open a new tab, with the tab in container
// `container_id`. Navigate() itself when that is empty or `params` don't
// make a new tab.
base::WeakPtr<content::NavigationHandle> NavigateInFirefoxContainer(
    NavigateParams& params,
    const std::string& container_id);

// tabs.query()'s cookieStoreId: whether `contents` is in that cookie store,
// or one of those of a list.
bool MatchesFirefoxCookieStore(
    content::WebContents& contents,
    const api::tabs::Query::Params::QueryInfo::CookieStoreId& cookie_store_id);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_CONTAINER_TAB_H_
