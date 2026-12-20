// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_DOWNLOADS_FIREFOX_DOWNLOAD_STATE_H_
#define CHROME_BROWSER_EXTENSIONS_API_DOWNLOADS_FIREFOX_DOWNLOAD_STATE_H_

#include "base/values.h"
#include "chrome/browser/download/download_query.h"

namespace download {
class DownloadItem;
}

namespace extensions {

class Extension;

namespace api::downloads {
struct DownloadQuery;
}

// Firefox add-ons (dubna's webextensions/README.md): the properties of a
// downloads.DownloadItem that Firefox gives other values than Chromium does.
// In Firefox a paused download is a cancelled one that kept its data:
// "interrupted" by USER_CANCELED, with `paused` and `canResume`, where
// Chromium says "in_progress". The file exists once the download completes,
// and an unknown size is -1. `error` is left out when there is none.
base::DictValue FirefoxDownloadState(const download::DownloadItem& item);

// `chromium_item`, the DownloadItem that Chromium makes of `item`, as a Firefox
// add-on gets it.
base::DictValue FirefoxDownloadItem(const download::DownloadItem& item,
                                    base::DictValue chromium_item);

// For a Firefox add-on (IsFirefoxAddOn()), takes the properties above out of
// `query`, a query of downloads.search() or erase(), and returns the filter
// that compares them with Firefox's values. Null when `query` has none of them,
// and for other extensions.
DownloadQuery::FilterCallback TakeFirefoxDownloadFilter(
    const Extension* extension,
    api::downloads::DownloadQuery& query);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_DOWNLOADS_FIREFOX_DOWNLOAD_STATE_H_
