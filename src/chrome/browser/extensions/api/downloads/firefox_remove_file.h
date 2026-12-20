// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_DOWNLOADS_FIREFOX_REMOVE_FILE_H_
#define CHROME_BROWSER_EXTENSIONS_API_DOWNLOADS_FIREFOX_REMOVE_FILE_H_

#include <string>

#include "base/functional/callback.h"

namespace download {
class DownloadItem;
}

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): downloads.removeFile() of
// a Firefox add-on for `item`, which is complete. Firefox looks for the file on
// the disk: it removes one that came back after an earlier removeFile(), where
// Chromium goes by what it knows of the file, and it refuses when the file is
// gone. Gives `callback` Firefox's error, empty once the file is removed.
void RemoveFirefoxDownloadFile(download::DownloadItem& item,
                               base::OnceCallback<void(std::string)> callback);

// To be called before another extension's downloads.removeFile() deletes the
// file of `item`, with the callback for DownloadItem::DeleteFile(). Returns the
// one to give it instead, which takes the note back when the file couldn't be
// deleted: it may go in another way later. Only the events of Firefox add-ons
// (IsFirefoxAddOn()) go by the note.
base::OnceCallback<void(bool)> NoteFirefoxRemoveFile(
    download::DownloadItem& item,
    base::OnceCallback<void(bool)> callback);

// Whether downloads.removeFile() removed the file of `item`: Firefox doesn't
// report that as a change of `exists`, as it does when the file goes in
// another way.
bool IsFirefoxRemovedFile(const download::DownloadItem& item);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_DOWNLOADS_FIREFOX_REMOVE_FILE_H_
