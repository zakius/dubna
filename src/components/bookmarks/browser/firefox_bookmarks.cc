// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "components/bookmarks/browser/firefox_bookmarks.h"

#include <string>

#include "components/bookmarks/browser/bookmark_model.h"
#include "components/bookmarks/browser/bookmark_node.h"
#include "components/bookmarks/browser/titled_url_node.h"
#include "url/gurl.h"

namespace bookmarks {

namespace {

const BookmarkNode* FindMenuFolderIn(const BookmarkNode& folder) {
  for (const auto& child : folder.children()) {
    if (!child->is_folder()) {
      continue;
    }
    std::string guid;
    if (child->GetMetaInfo(kFirefoxGuidKey, &guid) &&
        guid == kFirefoxMenuGuid) {
      return child.get();
    }
    if (const BookmarkNode* menu = FindMenuFolderIn(*child)) {
      return menu;
    }
  }
  return nullptr;
}

}  // namespace

const BookmarkNode* FindFirefoxMenuFolder(const BookmarkModel& model) {
  return FindMenuFolderIn(*model.root_node());
}

const BookmarkNode* AddFirefoxMenuFolder(BookmarkModel& model,
                                         const BookmarkNode& parent) {
  // The GUID is there from the start, so that whoever hears of the new folder
  // knows it.
  const BookmarkNode::MetaInfoMap meta_info = {
      {kFirefoxGuidKey, kFirefoxMenuGuid}};
  return model.AddFolder(&parent, parent.children().size(), kFirefoxMenuTitle,
                         &meta_info);
}

bool IsFirefoxSeparator(const TitledUrlNode& node) {
  return node.GetTitledUrlNodeUrl() == kFirefoxSeparatorUrl &&
         node.GetTitledUrlNodeTitle() == kFirefoxSeparatorTitle;
}

}  // namespace bookmarks
