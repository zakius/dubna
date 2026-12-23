// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_BOOKMARKS_CORE_FIREFOX_BOOKMARK_NODES_H_
#define CHROME_BROWSER_EXTENSIONS_API_BOOKMARKS_CORE_FIREFOX_BOOKMARK_NODES_H_

#include <optional>
#include <string>
#include <string_view>

#include "base/memory/scoped_refptr.h"
#include "base/values.h"
#include "chrome/common/extensions/api/bookmarks.h"
#include "extensions/browser/event_router.h"
#include "extensions/common/event_args.h"

class GURL;

namespace bookmarks {
class BookmarkModel;
class BookmarkNode;
}  // namespace bookmarks

namespace extensions {

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): Firefox's bookmark nodes
// have a type, "bookmark", "folder" or "separator", in what the bookmarks API
// returns and in its events. Chromium's nodes have none: a node without a URL
// is a folder, and a separator is a bookmark that is known by its URL and title
// (components/bookmarks/browser/firefox_bookmarks.h). Firefox's fixed folders
// have Firefox's IDs there too, in `id`, `parentId` and the events' parent IDs
// (firefox_bookmark_ids.h), and Firefox's titles when the browser is in
// English; its UI keeps its own titles. The Bookmarks Menu is in the root
// there, though its folder is in Other bookmarks, or not there yet.
// Returns `results`, what the bookmarks function `function_name`
// ("bookmarks.get"), called with `args`, answers `extension`, with Firefox's
// nodes for a Firefox add-on, and as they are for another extension.
base::ListValue FirefoxBookmarkResults(const Extension* extension,
                                       const bookmarks::BookmarkModel& model,
                                       std::string_view function_name,
                                       const base::ListValue& args,
                                       base::ListValue results);

// The same for the bookmarks event `event_name` with `event_args`: the
// callback that gives a Firefox add-on the event with Firefox's IDs and
// nodes.
Event::WillDispatchCallback FirefoxBookmarkEventCallback(
    const std::string& event_name,
    scoped_refptr<const EventArgs> event_args);

// An empty folder with the ID kNoMenuFolderId, which isn't in the model, for a
// Firefox add-on that looks at its Bookmarks Menu before a bookmark in it has
// put the folder there: Firefox always has it.
const bookmarks::BookmarkNode* EmptyFirefoxMenuFolder();

// Firefox's bookmarks.create() takes the type of the node: a "folder" has no
// URL, even when it was given one, a "bookmark" needs one, where Chromium
// would make a folder, and a "separator" takes no title. Clears `url` for a
// folder, and sets `title` and `url` for a separator; sets `error` and returns
// false for what Firefox refuses. The schema has the type as a plain string: a
// named enum type would show on every extension's chrome.bookmarks, and
// Chromium allows no new inline enums.
bool ApplyFirefoxBookmarkType(const std::optional<std::string>& type,
                              std::u16string* title,
                              std::string* url,
                              std::string* error);

// Whether `node` is a separator to `extension`, a Firefox add-on.
bool IsFirefoxSeparatorFor(const Extension* extension,
                           const bookmarks::BookmarkNode& node);

// Firefox's error for a bookmarks.update() that gives a separator `title` or
// `url`, or an empty string when there is nothing to change: Firefox takes an
// empty title, which its separators have.
std::string FirefoxSeparatorUpdateError(const std::optional<std::string>& title,
                                        const GURL& url);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_BOOKMARKS_CORE_FIREFOX_BOOKMARK_NODES_H_
