// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_DOWNLOADS_FIREFOX_DOWNLOAD_STATE_H_
#define CHROME_BROWSER_EXTENSIONS_API_DOWNLOADS_FIREFOX_DOWNLOAD_STATE_H_

#include "base/values.h"

namespace download {
class DownloadItem;
}

namespace extensions {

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

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_DOWNLOADS_FIREFOX_DOWNLOAD_STATE_H_
