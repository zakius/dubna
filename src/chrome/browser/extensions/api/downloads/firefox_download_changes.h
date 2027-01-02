// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_DOWNLOADS_FIREFOX_DOWNLOAD_CHANGES_H_
#define CHROME_BROWSER_EXTENSIONS_API_DOWNLOADS_FIREFOX_DOWNLOAD_CHANGES_H_

#include <vector>

#include "base/values.h"
#include "extensions/browser/event_router.h"

namespace download {
class DownloadItem;
}

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): Firefox's
// downloads.onChanged reports fewer properties than Chromium's, with Firefox's
// values (firefox_download_state.h): state, paused, canResume, error and
// exists. (Its endTime never changes: Firefox doesn't implement it.) So a
// Firefox add-on gets events of its own, and other extensions Chromium's.

// Firefox's events for what changed in `item` since the last call, in order,
// each change with both its previous and its current value. None on the first
// call for an item, which is to be made when the item is created, nor while no
// Firefox add-on has the downloads permission.
std::vector<base::DictValue> TakeFirefoxDownloadChanges(
    download::DownloadItem& item);

// Sends an event to Firefox add-ons alone, or to all other extensions.
Event::WillDispatchCallback ForFirefoxAddOns(bool firefox_add_ons);

// Gives a Firefox add-on Firefox's item in downloads.onCreated, whose item is
// `chromium_item` for other extensions. In Firefox that item has its file name.
// Chromium finds the name of a page's or the user's download a little later, or
// when the user picks it, so a Firefox add-on gets the event then:
// TakeFirefoxDownloadCreated().
Event::WillDispatchCallback FirefoxDownloadCreatedCallback(
    download::DownloadItem& item,
    const base::DictValue& chromium_item);

// Whether Firefox add-ons are to get downloads.onCreated for `item` now. To be
// called for each change, before TakeFirefoxDownloadChanges(), which has no
// events for a download that Firefox add-ons don't know yet.
bool TakeFirefoxDownloadCreated(download::DownloadItem& item);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_DOWNLOADS_FIREFOX_DOWNLOAD_CHANGES_H_
