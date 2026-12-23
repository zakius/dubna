// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_DOWNLOADS_FIREFOX_DOWNLOAD_STORE_H_
#define CHROME_BROWSER_EXTENSIONS_API_DOWNLOADS_FIREFOX_DOWNLOAD_STORE_H_

#include <string>

#include "chrome/common/extensions/api/downloads.h"

namespace content {
class BrowserContext;
class DownloadManager;
}  // namespace content

namespace download {
class DownloadItem;
class DownloadUrlParameters;
}  // namespace download

namespace extensions {

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): the cookie store
// (extensions/common/firefox_cookie_store.h) of a download: download()'s
// `incognito` and `cookieStoreId`, and the cookieStoreId of a DownloadItem.
// A private download belongs to the private profile. A container's belongs to
// the regular one, and its requests go through the container's storage
// partition. The download keeps the name of its partition, in the history too,
// so that it stays in it when it is resumed.

// Whether download() with `options`, called in `context`, makes a download of
// the profile that its caller isn't in: the private or the regular one. The
// calling page's frame can't stand for such a download, as it belongs to the
// other profile. False for other extensions.
bool IsFirefoxDownloadOfOtherProfile(
    const Extension* extension,
    content::BrowserContext& context,
    const api::downloads::DownloadOptions& options);

// The download manager for download() with `options`, which the Firefox add-on
// `extension` called in `context`. `include_incognito` is its access to private
// windows. Sets the storage partition of `params`. Null when Firefox refuses
// the options, with Firefox's `error`. A private download needs no private
// window open, as in Firefox: the private profile starts if it hasn't.
content::DownloadManager* FirefoxDownloadManager(
    const Extension& extension,
    content::BrowserContext& context,
    bool include_incognito,
    const api::downloads::DownloadOptions& options,
    download::DownloadUrlParameters& params,
    std::string& error);

// The cookieStoreId of `item`, whoever started it.
std::string FirefoxDownloadCookieStoreId(const download::DownloadItem& item);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_DOWNLOADS_FIREFOX_DOWNLOAD_STORE_H_
