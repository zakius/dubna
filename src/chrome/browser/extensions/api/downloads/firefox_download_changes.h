// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_DOWNLOADS_FIREFOX_DOWNLOAD_CHANGES_H_
#define CHROME_BROWSER_EXTENSIONS_API_DOWNLOADS_FIREFOX_DOWNLOAD_CHANGES_H_

#include "base/values.h"
#include "extensions/browser/event_router.h"

namespace download {
class DownloadItem;
}

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): Firefox's
// downloads.onChanged reports fewer properties than Chromium's: state, paused,
// canResume, error and exists. (Its endTime never changes: Firefox doesn't
// implement it.) Returns the callback that gives a Firefox add-on only those
// of `delta`, Chromium's event for `item`, each with both its previous and its
// current value, and no event when none is left. Other extensions get `delta`
// as it is.
Event::WillDispatchCallback FirefoxDownloadChangeCallback(
    const download::DownloadItem& item,
    const base::DictValue& delta);

// To be called before downloads.removeFile() deletes the file of `item`:
// Firefox doesn't report that as a change of `exists`, as it does when the
// file goes in another way.
void NoteFirefoxRemoveFile(download::DownloadItem& item);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_DOWNLOADS_FIREFOX_DOWNLOAD_CHANGES_H_
