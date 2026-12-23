// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/bookmarks_core/firefox_bookmark_ids.h"

#include <algorithm>

#include "base/strings/string_number_conversions.h"
#include "components/bookmarks/browser/bookmark_model.h"
#include "components/bookmarks/browser/bookmark_node.h"
#include "components/bookmarks/browser/firefox_bookmarks.h"
#include "extensions/common/firefox_add_on.h"

namespace extensions {

namespace {

const bookmarks::BookmarkNode* FirefoxFolder(
    const bookmarks::BookmarkModel& model,
    std::string_view id_string) {
  if (id_string == "root________") {
    return model.root_node();
  }
  if (id_string == "toolbar_____") {
    return model.account_bookmark_bar_node() ? model.account_bookmark_bar_node()
                                             : model.bookmark_bar_node();
  }
  if (id_string == "unfiled_____") {
    return model.account_other_node() ? model.account_other_node()
                                      : model.other_node();
  }
  if (id_string == "mobile______") {
    return model.account_mobile_node() ? model.account_mobile_node()
                                       : model.mobile_node();
  }
  if (id_string == bookmarks::kFirefoxMenuGuid) {
    return bookmarks::FindFirefoxMenuFolder(model);
  }
  return nullptr;
}

}  // namespace

bool ParseBookmarkId(const Extension* extension,
                     const bookmarks::BookmarkModel& model,
                     std::string_view id_string,
                     int64_t* id) {
  if (base::StringToInt64(id_string, id)) {
    // For a Firefox add-on, another spelling of a mapped folder's number
    // ("000000000000" for the root) finds nothing, as in Firefox. The number
    // itself still finds the folder: the API gave it before it gave Firefox's
    // IDs, and an add-on may have saved it.
    std::string number = base::NumberToString(*id);
    if (extension && IsFirefoxAddOn(*extension) && number != id_string &&
        FirefoxBookmarkFolders(model).ids.contains(number)) {
      // No node has the ID -1.
      *id = -1;
    }
    return true;
  }
  const bookmarks::BookmarkNode* folder =
      extension && IsFirefoxAddOn(*extension) ? FirefoxFolder(model, id_string)
                                              : nullptr;
  if (!folder) {
    return false;
  }
  *id = folder->id();
  return true;
}

void ToFirefoxBookmarkId(const bookmarks::BookmarkModel& model,
                         std::string* id_string) {
  const FirefoxBookmarkFolders folders(model);
  auto folder = folders.ids.find(*id_string);
  if (folder != folders.ids.end()) {
    *id_string = folder->second;
  }
}

FirefoxBookmarkFolders::FirefoxBookmarkFolders(
    const bookmarks::BookmarkModel& model)
    : menu(bookmarks::FindFirefoxMenuFolder(model)) {
  for (std::string_view id :
       {"root________", "toolbar_____", "unfiled_____", "mobile______"}) {
    if (const bookmarks::BookmarkNode* folder = FirefoxFolder(model, id)) {
      ids[base::NumberToString(folder->id())] = id;
    }
  }
  ids[base::NumberToString(menu ? menu->id() : kNoMenuFolderId)] =
      bookmarks::kFirefoxMenuGuid;
}

FirefoxBookmarkFolders::~FirefoxBookmarkFolders() = default;

bool IsFirefoxMenuFolder(const Extension* extension,
                         const bookmarks::BookmarkModel& model,
                         std::string id_string) {
  if (!extension || !IsFirefoxAddOn(*extension)) {
    return false;
  }
  ToFirefoxBookmarkId(model, &id_string);
  return id_string == bookmarks::kFirefoxMenuGuid;
}

void EnsureFirefoxMenuFolder(const Extension* extension,
                             bookmarks::BookmarkModel& model,
                             const std::optional<std::string>& parent_id) {
  if (extension && IsFirefoxAddOn(*extension) &&
      parent_id == bookmarks::kFirefoxMenuGuid &&
      !bookmarks::FindFirefoxMenuFolder(model)) {
    bookmarks::AddFirefoxMenuFolder(model,
                                    *FirefoxFolder(model, "unfiled_____"));
  }
}

void KeepFirefoxMenuFolder(const Extension* extension,
                           bookmarks::BookmarkModel& model,
                           int64_t id) {
  const bookmarks::BookmarkNode* menu = bookmarks::FindFirefoxMenuFolder(model);
  if (!extension || !IsFirefoxAddOn(*extension) || !menu) {
    return;
  }
  // The API doesn't remove the permanent folders.
  for (const bookmarks::BookmarkNode* folder = menu->parent();
       !folder->is_permanent_node(); folder = folder->parent()) {
    if (folder->id() == id) {
      const bookmarks::BookmarkNode* other =
          FirefoxFolder(model, "unfiled_____");
      model.Move(menu, other, other->children().size());
      return;
    }
  }
}

size_t FromFirefoxBookmarkIndex(const Extension* extension,
                                const bookmarks::BookmarkModel& model,
                                const bookmarks::BookmarkNode& parent,
                                size_t index) {
  if (!extension || !IsFirefoxAddOn(*extension)) {
    return index;
  }
  const bookmarks::BookmarkNode* menu = bookmarks::FindFirefoxMenuFolder(model);
  if (!menu || menu->parent() != &parent ||
      index < parent.GetIndexOf(menu).value()) {
    return index;
  }
  return std::min(index + 1, parent.children().size());
}

}  // namespace extensions
