// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef COMPONENTS_BOOKMARKS_BROWSER_FIREFOX_BOOKMARKS_H_
#define COMPONENTS_BOOKMARKS_BROWSER_FIREFOX_BOOKMARKS_H_

namespace bookmarks {

class BookmarkModel;
class BookmarkNode;

// The meta info that holds a node's Firefox GUID, written by Firefox Sync. Its
// name is in the users' bookmark files, so it can't change.
inline constexpr char kFirefoxGuidKey[] = "oganesson.firefox_sync.guid";

// Firefox's Bookmarks Menu, which Chromium doesn't have, is an ordinary folder
// here, found by this GUID in its meta info: the user sees it, may rename and
// move it, and a browser that doesn't know it keeps it. Firefox Sync and
// Firefox add-ons (dubna's webextensions/README.md) share the one folder. It
// is there once one of them puts a bookmark into the Bookmarks Menu.
inline constexpr char kFirefoxMenuGuid[] = "menu________";
inline constexpr char16_t kFirefoxMenuTitle[] = u"Bookmarks Menu";

// The Bookmarks Menu folder, wherever the user moved it, or null.
const BookmarkNode* FindFirefoxMenuFolder(const BookmarkModel& model);

// Adds the Bookmarks Menu folder at the end of `parent`.
const BookmarkNode* AddFirefoxMenuFolder(BookmarkModel& model,
                                         const BookmarkNode& parent);

}  // namespace bookmarks

#endif  // COMPONENTS_BOOKMARKS_BROWSER_FIREFOX_BOOKMARKS_H_
