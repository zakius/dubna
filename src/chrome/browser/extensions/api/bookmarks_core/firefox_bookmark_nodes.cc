// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/bookmarks_core/firefox_bookmark_nodes.h"

#include <stdint.h>

#include <algorithm>
#include <optional>
#include <string_view>
#include <utility>

#include "base/functional/bind.h"
#include "base/i18n/rtl.h"
#include "base/json/string_escape.h"
#include "base/no_destructor.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "base/uuid.h"
#include "chrome/browser/bookmarks/bookmark_model_factory.h"
#include "chrome/browser/extensions/api/bookmarks_core/firefox_bookmark_ids.h"
#include "chrome/browser/extensions/bookmarks/bookmarks_error_constants.h"
#include "components/bookmarks/browser/bookmark_model.h"
#include "components/bookmarks/browser/bookmark_node.h"
#include "components/bookmarks/browser/firefox_bookmarks.h"
#include "extensions/common/firefox_add_on.h"
#include "url/gurl.h"

namespace extensions {

namespace {

// The title that Firefox gives its fixed folder `firefox_id`, or none. Firefox
// gives it in the user's language, so in another language than English the
// folders keep this browser's own translated titles.
std::optional<std::string_view> FirefoxFolderTitle(
    std::string_view firefox_id) {
  std::string_view title;
  if (firefox_id == bookmarks::kFirefoxMenuGuid) {
    // The folder has this title in every language, whatever the user calls it.
    return "Bookmarks Menu";
  }
  if (firefox_id == "toolbar_____") {
    title = "Bookmarks Toolbar";
  } else if (firefox_id == "unfiled_____") {
    title = "Other Bookmarks";
  } else if (firefox_id == "mobile______") {
    title = "Mobile Bookmarks";
  } else {
    return std::nullopt;
  }
  if (!base::i18n::GetConfiguredLocale().starts_with("en")) {
    return std::nullopt;
  }
  return title;
}

// Whether `info`, a node or onChanged's ChangeInfo, is a separator's.
bool IsSeparator(const base::DictValue& info) {
  const std::string* url = info.FindString("url");
  return url && *url == bookmarks::kFirefoxSeparatorUrl &&
         *info.FindString("title") ==
             base::UTF16ToUTF8(bookmarks::kFirefoxSeparatorTitle);
}

// Puts `nodes`, which search() found, in the order in which they were made, as
// Firefox reads them. Chromium has them in the order of the tree. A newer node
// has a higher ID.
void SortByAge(base::ListValue& nodes) {
  std::ranges::sort(nodes, {}, [](const base::Value& node) {
    int64_t id = 0;
    base::StringToInt64(*node.GetDict().FindString("id"), &id);
    return id;
  });
}

// Turns nodes of the bookmarks API into Firefox's: their type, the fixed
// folders' IDs and titles, and the Bookmarks Menu, which is a folder inside
// another one here, in the root, before the other fixed folders.
class FirefoxTree {
 public:
  explicit FirefoxTree(const bookmarks::BookmarkModel& model)
      : folders_(model) {
    if (folders_.menu) {
      const bookmarks::BookmarkNode* parent = folders_.menu->parent();
      menu_parent_ = base::NumberToString(parent->id());
      menu_index_ = static_cast<int>(parent->GetIndexOf(folders_.menu).value());
    }
  }

  // Firefox's ID of the node with the ID `number`.
  std::string Id(const std::string& number) const {
    auto folder = folders_.ids.find(number);
    return folder == folders_.ids.end() ? number : std::string(folder->second);
  }

  bool IsMenu(const std::string& number) const {
    return Id(number) == bookmarks::kFirefoxMenuGuid;
  }

  // Firefox's index of a node whose index in the folder `parent` is `index`.
  int Index(const std::string& parent, int index) const {
    return Index(parent, index, menu_index_);
  }

  // Changes `info`, onMoved's MoveInfo.
  void ConvertMove(base::DictValue& info) const {
    const std::string parent = *info.FindString("parentId");
    const std::string old_parent = *info.FindString("oldParentId");
    const int index = *info.FindInt("index");
    const int old_index = *info.FindInt("oldIndex");
    // Where the Bookmarks Menu is among the other nodes, without the moved one.
    const int menu_index =
        menu_index_ - (parent == menu_parent_ && index < menu_index_);
    info.Set("parentId", Id(parent));
    info.Set("oldParentId", Id(old_parent));
    info.Set("index", Index(parent, index, menu_index));
    info.Set("oldIndex", Index(old_parent, old_index, menu_index));
  }

  // Changes `node` and its children. Chromium gives a bookmark a URL and a
  // folder none.
  void ConvertNode(base::DictValue& node) {
    if (IsSeparator(node)) {
      node.Set("type", "separator");
      node.Set("title", "");
    } else {
      node.Set("type", node.contains("url") ? "bookmark" : "folder");
    }
    const std::string id = Id(*node.FindString("id"));
    node.Set("id", id);
    if (std::optional<std::string_view> title = FirefoxFolderTitle(id)) {
      node.Set("title", *title);
    }
    // onRemoved's node has no parent.
    if (id == bookmarks::kFirefoxMenuGuid) {
      node.Set("parentId", "root________");
      node.Set("index", 0);
    } else if (const std::string* parent = node.FindString("parentId")) {
      const std::string parent_number = *parent;
      node.Set("parentId", Id(parent_number));
      node.Set("index", Index(parent_number, *node.FindInt("index")));
    }
    base::ListValue* children = node.FindList("children");
    if (!children) {
      return;
    }
    ConvertChildren(*children);
    if (id == "root________") {
      if (menu_.is_none()) {
        base::DictValue menu = NewMenuNode();
        menu.Set("children", base::ListValue());
        menu_ = base::Value(std::move(menu));
      }
      children->Insert(children->begin(), std::move(menu_));
    }
  }

  // Changes `nodes`, the children of a folder or what search() found, and takes
  // the Bookmarks Menu out of them: search() finds no fixed folder.
  void ConvertChildren(base::ListValue& nodes) {
    for (auto node = nodes.begin(); node != nodes.end();) {
      const bool is_menu = IsMenu(*node->GetDict().FindString("id"));
      ConvertNode(node->GetDict());
      if (is_menu) {
        menu_ = std::move(*node);
        node = nodes.erase(node);
      } else {
        ++node;
      }
    }
  }

  // The Bookmarks Menu without its children.
  base::DictValue NewMenuNode() {
    const bookmarks::BookmarkNode& menu =
        folders_.menu ? *folders_.menu : *EmptyFirefoxMenuFolder();
    api::bookmarks::BookmarkTreeNode node;
    node.id = base::NumberToString(menu.id());
    node.date_added = menu.date_added().InMillisecondsSinceUnixEpoch();
    node.date_group_modified =
        menu.date_folder_modified().InMillisecondsSinceUnixEpoch();
    node.syncing = false;
    base::DictValue dict = node.ToValue();
    ConvertNode(dict);
    return dict;
  }

 private:
  int Index(const std::string& parent, int index, int menu_index) const {
    if (Id(parent) == "root________") {
      return index + 1;
    }
    return parent == menu_parent_ && menu_index < index ? index - 1 : index;
  }

  const FirefoxBookmarkFolders folders_;
  // The number of the folder that the Bookmarks Menu is in, empty while it
  // isn't there, and its index in it.
  std::string menu_parent_;
  int menu_index_ = 0;
  // The Bookmarks Menu's node, on its way from its place to the root.
  base::Value menu_;
};

bool WillDispatchFirefoxBookmarkEvent(
    const std::string& event_name,
    const scoped_refptr<const EventArgs>& event_args,
    content::BrowserContext* browser_context,
    mojom::ContextType target_context,
    const Extension* extension,
    const base::DictValue* listener_filter,
    std::optional<base::ListValue>& event_args_out,
    mojom::EventFilteringInfoPtr& event_filtering_info_out,
    bool* dispatch_separate_event_out) {
  if (!extension || !IsFirefoxAddOn(*extension)) {
    return true;
  }
  const bookmarks::BookmarkModel& model =
      *BookmarkModelFactory::GetForBrowserContext(browser_context);
  event_args_out = event_args->data.Clone();
  base::ListValue& args = *event_args_out;
  // Each event but onImportBegan and onImportEnded has the node's ID first,
  // then an object: the node for onCreated, and for the others its parent
  // IDs (onRemoved, onMoved), its node (onRemoved), or neither.
  if (args.size() < 2) {
    return true;
  }
  FirefoxTree tree(model);
  const std::string id = args[0].GetString();
  // The Bookmarks Menu is always there for a Firefox add-on, in the root and
  // with the same title, so it hears nothing of the folder's own changes.
  if (tree.IsMenu(id) &&
      event_name != api::bookmarks::OnChildrenReordered::kEventName) {
    return false;
  }
  args[0] = base::Value(tree.Id(id));
  base::DictValue& info = args[1].GetDict();
  if (event_name == api::bookmarks::OnCreated::kEventName) {
    tree.ConvertNode(info);
  } else if (event_name == api::bookmarks::OnChanged::kEventName) {
    if (IsSeparator(info)) {
      info.Set("title", "");
    }
  } else if (event_name == api::bookmarks::OnMoved::kEventName) {
    tree.ConvertMove(info);
  } else if (event_name == api::bookmarks::OnRemoved::kEventName) {
    const std::string parent = *info.FindString("parentId");
    info.Set("index", tree.Index(parent, *info.FindInt("index")));
    info.Set("parentId", tree.Id(parent));
    // The node has left its parent, so Chromium gives it no parentId or index;
    // Firefox gives it where it was, as removeInfo has it.
    base::DictValue& node = *info.FindDict("node");
    tree.ConvertNode(node);
    node.Set("parentId", *info.FindString("parentId"));
    node.Set("index", *info.FindInt("index"));
  }
  return true;
}

}  // namespace

base::ListValue FirefoxBookmarkResults(const Extension* extension,
                                       const bookmarks::BookmarkModel& model,
                                       std::string_view function_name,
                                       const base::ListValue& args,
                                       base::ListValue results) {
  if (!extension || !IsFirefoxAddOn(*extension)) {
    return results;
  }
  FirefoxTree tree(model);
  const bool is_get_children = function_name == "bookmarks.getChildren";
  // A function answers one node (create(), move(), update()) or a list of
  // them (get(), getTree(), search() and the others).
  for (base::Value& result : results) {
    if (result.is_dict()) {
      tree.ConvertNode(result.GetDict());
    } else if (is_get_children || function_name == "bookmarks.search") {
      if (!is_get_children) {
        SortByAge(result.GetList());
      }
      tree.ConvertChildren(result.GetList());
    } else if (result.is_list()) {
      for (base::Value& node : result.GetList()) {
        tree.ConvertNode(node.GetDict());
      }
    }
  }
  int64_t id;
  if (is_get_children &&
      ParseBookmarkId(extension, model, args[0].GetString(), &id) &&
      id == model.root_node()->id()) {
    base::ListValue& children = results[0].GetList();
    children.Insert(children.begin(), base::Value(tree.NewMenuNode()));
  }
  return results;
}

const bookmarks::BookmarkNode* EmptyFirefoxMenuFolder() {
  static base::NoDestructor<bookmarks::BookmarkNode> menu(
      kNoMenuFolderId, base::Uuid::GenerateRandomV4(), GURL());
  menu->set_date_folder_modified(menu->date_added());
  return menu.get();
}

Event::WillDispatchCallback FirefoxBookmarkEventCallback(
    const std::string& event_name,
    scoped_refptr<const EventArgs> event_args) {
  return base::BindRepeating(&WillDispatchFirefoxBookmarkEvent, event_name,
                             std::move(event_args));
}

bool ApplyFirefoxBookmarkType(const std::optional<std::string>& type,
                              std::u16string* title,
                              std::string* url,
                              std::string* error) {
  if (!type) {
    return true;
  }
  if (*type == "folder") {
    url->clear();
    return true;
  }
  if (*type == "bookmark") {
    if (url->empty()) {
      *error = bookmarks_errors::kInvalidUrlError;
      return false;
    }
    return true;
  }
  if (*type == "separator") {
    if (!title->empty()) {
      *error = bookmarks_errors::kInvalidUrlError;
      return false;
    }
    *title = bookmarks::kFirefoxSeparatorTitle;
    *url = bookmarks::kFirefoxSeparatorUrl;
    return true;
  }
  *error =
      "Error at property 'type': Value must be one of bookmark, folder, "
      "separator.";
  return false;
}

bool IsFirefoxSeparatorFor(const Extension* extension,
                           const bookmarks::BookmarkNode& node) {
  return extension && IsFirefoxAddOn(*extension) &&
         bookmarks::IsFirefoxSeparator(node);
}

std::string FirefoxSeparatorUpdateError(const std::optional<std::string>& title,
                                        const GURL& url) {
  const bool has_title = title && !title->empty();
  if (!has_title && url.is_empty()) {
    return std::string();
  }
  return base::StrCat(
      {"Bookmarks.sys.mjs: update: Invalid value for property '",
       has_title ? "title" : "url",
       "': ", base::GetQuotedJSONString(has_title ? *title : url.spec())});
}

}  // namespace extensions
