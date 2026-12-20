// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_DOWNLOADS_FIREFOX_FILE_ICON_H_
#define CHROME_BROWSER_EXTENSIONS_API_DOWNLOADS_FIREFOX_FILE_ICON_H_

#include <string>

#include "base/functional/callback.h"

namespace download {
class DownloadItem;
}

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): the icon that
// downloads.getFileIcon() gives a Firefox add-on for the file of `item`.
// Firefox draws it at any size from 1 to 127, and the image has that many
// pixels on every display; Chromium's is 16 or 32, times the display's scale.
// Gives `callback` a data: URL, empty when the system has no icon (Android).
void LoadFirefoxFileIcon(const download::DownloadItem& item,
                         int size,
                         base::OnceCallback<void(const std::string&)> callback);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_DOWNLOADS_FIREFOX_FILE_ICON_H_
