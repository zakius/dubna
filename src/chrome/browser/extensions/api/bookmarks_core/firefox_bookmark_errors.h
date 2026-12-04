// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_BOOKMARKS_CORE_FIREFOX_BOOKMARK_ERRORS_H_
#define CHROME_BROWSER_EXTENSIONS_API_BOOKMARKS_CORE_FIREFOX_BOOKMARK_ERRORS_H_

#include <string>
#include <string_view>

#include "base/values.h"

namespace bookmarks {
class BookmarkModel;
}

namespace extensions {

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): the text of the error
// with which the bookmarks function `function_name` ("bookmarks.get"), called
// with `args`, refuses `extension`, where Chromium's text is `error`. A
// Firefox add-on gets Firefox's text, which its bookmarks API
// (ext-bookmarks.js) passes on from Places, so add-ons and Firefox's tests can
// compare it. Firefox checks, in this order: the root's ID
// ("root________") in a change, then the form of the IDs, which must be
// GUIDs (12 letters, digits, - or _), or here IDs the API takes
// (ParseBookmarkId()), then whether the nodes are there. Where Chromium finds
// another fault first, the text is for the fault Chromium found. Other
// extensions, other functions and the refusals Firefox has no text for keep
// `error`.
std::string FirefoxBookmarkError(const Extension* extension,
                                 const bookmarks::BookmarkModel& model,
                                 std::string_view function_name,
                                 const base::ListValue& args,
                                 std::string error);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_BOOKMARKS_CORE_FIREFOX_BOOKMARK_ERRORS_H_
