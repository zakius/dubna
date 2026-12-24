// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_HISTORY_FIREFOX_HISTORY_ADD_URL_H_
#define CHROME_BROWSER_EXTENSIONS_API_HISTORY_FIREFOX_HISTORY_ADD_URL_H_

#include <string>

#include "chrome/common/extensions/api/history.h"

class GURL;

namespace history {
class HistoryService;
}

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): history.addUrl() with
// Firefox's `title`, `transition` and `visitTime`, where Chromium adds a link
// visit of this moment without a title. Returns Firefox's error, or an empty
// string.
std::string AddFirefoxHistoryUrl(
    history::HistoryService& service,
    const GURL& url,
    const api::history::AddUrl::Params::Details& details);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_HISTORY_FIREFOX_HISTORY_ADD_URL_H_
