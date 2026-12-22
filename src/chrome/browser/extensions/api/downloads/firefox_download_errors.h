// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_DOWNLOADS_FIREFOX_DOWNLOAD_ERRORS_H_
#define CHROME_BROWSER_EXTENSIONS_API_DOWNLOADS_FIREFOX_DOWNLOAD_ERRORS_H_

#include <string>
#include <string_view>

#include "base/functional/function_ref.h"
#include "base/values.h"

namespace download {
class DownloadItem;
}

namespace extensions {

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): the error with which
// Firefox's downloads API (ext-downloads.js) refuses the call of
// `function_name` ("downloads.pause") with `args`. Empty when it takes the
// call, and for other extensions. The checks come before Chromium's own,
// since Firefox also refuses calls that Chromium takes: cancel() of an unknown
// or a complete download, and resume() of one that isn't paused.
// open() needs `user_gesture` before anything else, as in Firefox.
// `get_download` finds a download that `extension` may see by its ID, or
// returns null.
std::string FirefoxDownloadError(
    const Extension* extension,
    std::string_view function_name,
    const base::ListValue& args,
    bool user_gesture,
    base::FunctionRef<download::DownloadItem*(int)> get_download);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_DOWNLOADS_FIREFOX_DOWNLOAD_ERRORS_H_
