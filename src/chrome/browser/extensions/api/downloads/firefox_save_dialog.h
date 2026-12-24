// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_DOWNLOADS_FIREFOX_SAVE_DIALOG_H_
#define CHROME_BROWSER_EXTENSIONS_API_DOWNLOADS_FIREFOX_SAVE_DIALOG_H_

#include <string>

#include "base/functional/callback_forward.h"

namespace download {
class DownloadItem;
}

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): when Firefox asks where
// to save a download, downloads.download() settles once the user answers, and
// fails when they cancel. Chromium's settles before it asks.

// Runs `callback` when download() of the new `item` may settle, with Firefox's
// error when the user cancelled the save dialog. That is at once for a download
// that has no dialog, or only the one that every private download has.
void WaitForFirefoxSaveDialog(download::DownloadItem& item,
                              base::OnceCallback<void(std::string)> callback);

// The user chose where to save `item`. Does nothing for a download that no
// Firefox add-on waits for.
void OnFirefoxSaveDialogAccepted(download::DownloadItem& item);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_DOWNLOADS_FIREFOX_SAVE_DIALOG_H_
