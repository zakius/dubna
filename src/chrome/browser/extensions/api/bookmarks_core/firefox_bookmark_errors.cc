// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/bookmarks_core/firefox_bookmark_errors.h"

#include <stdint.h>

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/json/string_escape.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "chrome/browser/extensions/api/bookmarks_core/firefox_bookmark_ids.h"
#include "chrome/browser/extensions/bookmarks/bookmarks_error_constants.h"
#include "extensions/common/firefox_add_on.h"

namespace extensions {

namespace {

namespace errors = bookmarks_errors;

using bookmarks::BookmarkModel;

// A name in the info that Firefox's API gives Places, and its value as JSON.
using InfoField = std::pair<std::string_view, std::string>;

constexpr std::string_view kRootId = "root________";

// ext-bookmarks.js' throwIfRootId().
constexpr char kRootError[] = "The bookmark root cannot be modified";

// Firefox's PlacesUtils.isValidGuid().
bool IsFirefoxGuid(std::string_view id) {
  if (id.size() != 12) {
    return false;
  }
  for (char c : id) {
    if (!base::IsAsciiAlphaNumeric(c) && c != '-' && c != '_') {
      return false;
    }
  }
  return true;
}

bool TakesId(const Extension& extension,
             const BookmarkModel& model,
             std::string_view id) {
  int64_t unused;
  return ParseBookmarkId(&extension, model, id, &unused);
}

// Whether Firefox refuses `id` by its form, before it looks for the node: it
// is neither a GUID nor an ID that the API here takes.
bool IsMalformed(const Extension& extension,
                 const BookmarkModel& model,
                 std::string_view id) {
  return !IsFirefoxGuid(id) && !TakesId(extension, model, id);
}

// JSON.stringify() of a string. base::EscapeJSONString() also escapes "<",
// U+2028 and U+2029, which JSON.stringify() doesn't.
std::string Quoted(std::string_view text) {
  std::string json;
  base::EscapeJSONString(text, /*put_in_quotes=*/true, &json);
  return json;
}

// What Firefox's API says where Places refused the info it gave it before
// looking at the bookmarks: "Invalid bookmark: " and the info's JSON.
std::string InvalidBookmark(const std::vector<InfoField>& fields) {
  std::string json = "{";
  for (const InfoField& field : fields) {
    if (json.size() > 1) {
      json += ",";
    }
    base::StrAppend(&json, {Quoted(field.first), ":", field.second});
  }
  json += "}";
  return base::StrCat({"Invalid bookmark: ", json});
}

// The info of bookmarks.create(): its title, type, the URL of a bookmark, the
// index and the parent's ID, in this order.
std::vector<InfoField> CreateInfo(const base::DictValue& details) {
  const std::string* title = details.FindString("title");
  const std::string* type = details.FindString("type");
  const std::string* url = details.FindString("url");
  std::optional<int> index = details.FindInt("index");
  const std::string* parent_id = details.FindString("parentId");

  // Places' TYPE_BOOKMARK, TYPE_FOLDER and TYPE_SEPARATOR. Without a type, a
  // node with a URL is a bookmark.
  int type_code = url ? 1 : 2;
  if (type && *type == "bookmark") {
    type_code = 1;
  } else if (type && *type == "folder") {
    type_code = 2;
  } else if (type && *type == "separator") {
    type_code = 3;
  }

  std::vector<InfoField> fields;
  fields.emplace_back("title", Quoted(title ? *title : ""));
  fields.emplace_back("type", base::NumberToString(type_code));
  if (type_code == 1) {
    fields.emplace_back("url", Quoted(url ? *url : ""));
  }
  if (index) {
    fields.emplace_back("index", base::NumberToString(*index));
  }
  fields.emplace_back("parentGuid",
                      Quoted(parent_id ? *parent_id : "unfiled_____"));
  return fields;
}

std::string CreateError(const Extension& extension,
                        const BookmarkModel& model,
                        const base::ListValue& args,
                        const std::string& error) {
  const base::DictValue* details = args[0].GetIfDict();
  if (!details) {
    return error;
  }
  const std::string* parent_id = details->FindString("parentId");
  if (parent_id && *parent_id == kRootId) {
    return kRootError;
  }
  if ((parent_id && IsMalformed(extension, model, *parent_id)) ||
      error == errors::kInvalidUrlError) {
    return InvalidBookmark(CreateInfo(*details));
  }
  if (error == errors::kInvalidIdError || error == errors::kNoParentError) {
    return "parentGuid must be valid";
  }
  if (error == errors::kInvalidParentError) {
    return "parentGuid must be a folder";
  }
  return error;
}

std::string GetError(const Extension& extension,
                     const BookmarkModel& model,
                     const base::ListValue& args,
                     const std::string& error) {
  if (error == errors::kNoNodeError) {
    return "Bookmark not found";
  }
  if (error != errors::kInvalidIdError) {
    return error;
  }
  std::vector<std::string> ids;
  if (const std::string* id = args[0].GetIfString()) {
    ids.push_back(*id);
  } else if (const base::ListValue* list = args[0].GetIfList()) {
    for (const base::Value& item : *list) {
      if (item.is_string()) {
        ids.push_back(item.GetString());
      }
    }
  }
  // Both look up the IDs in order, so the first one that the API here doesn't
  // take is the one refused. Firefox looks for a GUID and finds none.
  for (const std::string& id : ids) {
    if (TakesId(extension, model, id)) {
      continue;
    }
    if (IsFirefoxGuid(id)) {
      return "Bookmark not found";
    }
    return base::StrCat(
        {"Bookmarks.sys.mjs: fetch: Invalid value for property 'guid': ",
         Quoted(id)});
  }
  return error;
}

std::string MoveError(const Extension& extension,
                      const BookmarkModel& model,
                      const base::ListValue& args,
                      const std::string& error) {
  const std::string* id = args[0].GetIfString();
  const base::DictValue* destination =
      args.size() > 1 ? args[1].GetIfDict() : nullptr;
  if (!id || !destination) {
    return error;
  }
  const std::string* parent_id = destination->FindString("parentId");
  if (*id == kRootId || (parent_id && *parent_id == kRootId)) {
    return kRootError;
  }
  if (IsMalformed(extension, model, *id) ||
      (parent_id && IsMalformed(extension, model, *parent_id))) {
    std::vector<InfoField> fields;
    fields.emplace_back("guid", Quoted(*id));
    if (parent_id) {
      fields.emplace_back("parentGuid", Quoted(*parent_id));
    }
    // Places' DEFAULT_INDEX without an index.
    int index = destination->FindInt("index").value_or(-1);
    fields.emplace_back("index", base::NumberToString(index));
    return InvalidBookmark(fields);
  }
  if (error == errors::kNoNodeError ||
      (error == errors::kInvalidIdError && !TakesId(extension, model, *id))) {
    return "No bookmarks found for the provided GUID";
  }
  if (error == errors::kNoParentError || error == errors::kInvalidIdError) {
    return "No bookmarks found for the provided parentGuid";
  }
  if (error == errors::kInvalidParentError) {
    return "parentGuid must be a folder";
  }
  if (error == errors::kInvalidMoveDestinationError) {
    return "Cannot insert a folder into itself or one of its descendants";
  }
  if (error == errors::kModifySpecialError) {
    return "It's not possible to move Places root folders.";
  }
  return error;
}

std::string UpdateError(const Extension& extension,
                        const BookmarkModel& model,
                        const base::ListValue& args,
                        const std::string& error) {
  const std::string* id = args[0].GetIfString();
  const base::DictValue* changes =
      args.size() > 1 ? args[1].GetIfDict() : nullptr;
  if (!id || !changes) {
    return error;
  }
  if (*id == kRootId) {
    return kRootError;
  }
  if (IsMalformed(extension, model, *id) || error == errors::kInvalidUrlError) {
    std::vector<InfoField> fields;
    fields.emplace_back("guid", Quoted(*id));
    if (const std::string* title = changes->FindString("title")) {
      fields.emplace_back("title", Quoted(*title));
    }
    if (const std::string* url = changes->FindString("url")) {
      fields.emplace_back("url", Quoted(*url));
    }
    return InvalidBookmark(fields);
  }
  // Chromium says kNoParentError for a node that isn't there.
  if (error == errors::kInvalidIdError || error == errors::kNoNodeError ||
      error == errors::kNoParentError) {
    return "No bookmarks found for the provided GUID";
  }
  return error;
}

std::string RemoveError(const Extension& extension,
                        const BookmarkModel& model,
                        const base::ListValue& args,
                        const std::string& error) {
  const std::string* id = args[0].GetIfString();
  if (!id) {
    return error;
  }
  if (*id == kRootId) {
    return kRootError;
  }
  // Places refuses to remove its fixed folders before it validates the info.
  if (IsMalformed(extension, model, *id) ||
      error == errors::kModifySpecialError) {
    return InvalidBookmark({{"guid", Quoted(*id)}});
  }
  if (error == errors::kInvalidIdError || error == errors::kNoNodeError) {
    return "No bookmarks found for the provided GUID.";
  }
  if (error == errors::kFolderNotEmptyError) {
    return "Cannot remove a non-empty folder.";
  }
  return error;
}

}  // namespace

std::string FirefoxBookmarkError(const Extension* extension,
                                 const BookmarkModel& model,
                                 std::string_view function_name,
                                 const base::ListValue& args,
                                 std::string error) {
  // Editing turned off by policy is this browser's refusal, in its words.
  if (!extension || !IsFirefoxAddOn(*extension) || args.empty() ||
      error == errors::kEditBookmarksDisabled) {
    return error;
  }
  bool no_node =
      error == errors::kInvalidIdError || error == errors::kNoNodeError;
  if (function_name == "bookmarks.get") {
    return GetError(*extension, model, args, error);
  }
  // Firefox's getChildren() and getSubTree() read the tree of a node that
  // isn't there, null, and throw JavaScript's TypeError.
  if (function_name == "bookmarks.getChildren" && no_node) {
    return "can't access property \"children\", root is null";
  }
  if (function_name == "bookmarks.getSubTree" && no_node) {
    return "can't access property \"guid\", node is null";
  }
  if (function_name == "bookmarks.create") {
    return CreateError(*extension, model, args, error);
  }
  if (function_name == "bookmarks.move") {
    return MoveError(*extension, model, args, error);
  }
  if (function_name == "bookmarks.update") {
    return UpdateError(*extension, model, args, error);
  }
  if (function_name == "bookmarks.remove" ||
      function_name == "bookmarks.removeTree") {
    return RemoveError(*extension, model, args, error);
  }
  return error;
}

}  // namespace extensions
