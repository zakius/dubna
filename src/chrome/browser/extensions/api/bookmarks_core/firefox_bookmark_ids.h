// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_BOOKMARKS_CORE_FIREFOX_BOOKMARK_IDS_H_
#define CHROME_BROWSER_EXTENSIONS_API_BOOKMARKS_CORE_FIREFOX_BOOKMARK_IDS_H_

#include <stddef.h>
#include <stdint.h>

#include <optional>
#include <string>
#include <string_view>

#include "base/containers/flat_map.h"
#include "base/memory/raw_ptr.h"

namespace bookmarks {
class BookmarkModel;
class BookmarkNode;
}  // namespace bookmarks

namespace extensions {

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): reads `id_string`, an ID
// that the bookmarks API was given by `extension`, into `id`. It is Chromium's
// number, or one of Firefox's fixed folder IDs, which Firefox add-ons pass as
// literals: "root________" is the root, "toolbar_____" the bookmarks bar,
// "unfiled_____" Other bookmarks, "mobile______" Mobile bookmarks, which
// Chromium's desktop hides, and the API refuses, while it is empty, and
// "menu________" the Bookmarks Menu folder
// (components/bookmarks/browser/firefox_bookmarks.h), once it is there. A
// folder that the account has is the account's, as where bookmarks.create()
// puts a bookmark without a parent. A Firefox add-on sees these folders only
// by Firefox's IDs (ToFirefoxBookmarkId()), so for it another spelling of their
// numbers finds nothing, as "000000000000" finds nothing in Firefox, where
// Chromium reads it as the root's 0. The numbers themselves still find them, as
// the API gave them before.
bool ParseBookmarkId(const Extension* extension,
                     const bookmarks::BookmarkModel& model,
                     std::string_view id_string,
                     int64_t* id);

// Firefox add-ons: replaces `id_string`, a node's ID in what the bookmarks API
// gives a Firefox add-on, with Firefox's ID when the node is one of the folders
// above.
void ToFirefoxBookmarkId(const bookmarks::BookmarkModel& model,
                         std::string* id_string);

// The folders above, for giving a whole tree Firefox's IDs: the Bookmarks Menu
// can be anywhere, so finding it reads the model.
struct FirefoxBookmarkFolders {
  explicit FirefoxBookmarkFolders(const bookmarks::BookmarkModel& model);
  ~FirefoxBookmarkFolders();

  // Null while the folder isn't there: Firefox always has one, so a Firefox
  // add-on then gets an empty one with the number kNoMenuFolderId.
  raw_ptr<const bookmarks::BookmarkNode> menu;
  // Firefox's IDs by the folders' numbers.
  base::flat_map<std::string, std::string_view> ids;
};

// No node has this ID.
inline constexpr int64_t kNoMenuFolderId = -1;

// Whether `extension` is a Firefox add-on and `id_string` is its Bookmarks
// Menu, there or not. Firefox doesn't let an add-on change its fixed folders.
bool IsFirefoxMenuFolder(const Extension* extension,
                         const bookmarks::BookmarkModel& model,
                         std::string id_string);

// Before `extension` puts a bookmark into the folder `parent_id`: a Firefox
// add-on's "menu________" gets its folder, in Other bookmarks, if it isn't
// there.
void EnsureFirefoxMenuFolder(const Extension* extension,
                             bookmarks::BookmarkModel& model,
                             const std::optional<std::string>& parent_id);

// Before `extension` removes the folder `id` with all that is in it: moves the
// Bookmarks Menu out of it, to Other bookmarks. A Firefox add-on doesn't see
// that the user moved the Bookmarks Menu there, so it doesn't mean to remove
// it.
void KeepFirefoxMenuFolder(const Extension* extension,
                           bookmarks::BookmarkModel& model,
                           int64_t id);

// The place in `parent` of `index`, which `extension` gave. A Firefox add-on
// sees the Bookmarks Menu folder in the root, as in Firefox, so it doesn't
// count it among the children of the folder that holds it.
size_t FromFirefoxBookmarkIndex(const Extension* extension,
                                const bookmarks::BookmarkModel& model,
                                const bookmarks::BookmarkNode& parent,
                                size_t index);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_BOOKMARKS_CORE_FIREFOX_BOOKMARK_IDS_H_
