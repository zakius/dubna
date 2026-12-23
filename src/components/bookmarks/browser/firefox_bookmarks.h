// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef COMPONENTS_BOOKMARKS_BROWSER_FIREFOX_BOOKMARKS_H_
#define COMPONENTS_BOOKMARKS_BROWSER_FIREFOX_BOOKMARKS_H_

namespace bookmarks {

class BookmarkModel;
class BookmarkNode;
class TitledUrlNode;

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

// A separator, which Firefox add-ons make and Chromium doesn't have, is an
// ordinary bookmark here, with the URL that Firefox's API gives a separator, an
// empty page, and a line for its title. Both stay with the node when it is
// moved, copied, exported, synced or read by a browser that doesn't know
// separators, which shows the line. Both make the separator: a bookmark that
// the user gave this URL, as a heading, keeps its name, and so does a separator
// that the user renames.
inline constexpr char kFirefoxSeparatorUrl[] = "data:";
inline constexpr char16_t kFirefoxSeparatorTitle[] = u"──────────";

bool IsFirefoxSeparator(const TitledUrlNode& node);

}  // namespace bookmarks

#endif  // COMPONENTS_BOOKMARKS_BROWSER_FIREFOX_BOOKMARKS_H_
