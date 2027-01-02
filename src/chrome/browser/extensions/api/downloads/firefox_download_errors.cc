// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/downloads/firefox_download_errors.h"

#include <algorithm>
#include <optional>

#include "base/files/file_path.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "chrome/browser/download/download_query.h"
#include "chrome/browser/extensions/api/downloads/download_extension_errors.h"
#include "chrome/browser/extensions/api/downloads/firefox_download_state.h"
#include "components/download/public/common/download_item.h"
#include "extensions/common/firefox_add_on.h"
#include "net/base/filename_util.h"
#include "net/http/http_util.h"
#include "url/gurl.h"

namespace extensions {

namespace {

using download::DownloadItem;

// The bounds of getFileIcon()'s size in Firefox's schema.
constexpr int kMinIconSize = 1;
constexpr int kMaxIconSize = 127;

// ext-downloads.js' DOWNLOAD_ITEM_FIELDS, which orderBy may name.
constexpr std::string_view kItemFields[] = {
    "id",         "url",
    "referrer",   "filename",
    "incognito",  "cookieStoreId",
    "danger",     "mime",
    "startTime",  "endTime",
    "estimatedEndTime", "state",
    "paused",     "canResume",
    "error",      "bytesReceived",
    "totalBytes", "fileSize",
    "exists",     "byExtensionId",
    "byExtensionName",
};

// Firefox's schema refuses the size before its API looks for the download.
std::string IconSizeError(const base::ListValue& args) {
  if (args.size() < 2 || !args[1].is_dict()) {
    return std::string();
  }
  std::optional<int> size = args[1].GetDict().FindInt("size");
  if (!size || (*size >= kMinIconSize && *size <= kMaxIconSize)) {
    return std::string();
  }
  std::string bound =
      *size < kMinIconSize
          ? base::StrCat({"small (must be at least ",
                          base::NumberToString(kMinIconSize), ")"})
          : base::StrCat({"big (must be at most ",
                          base::NumberToString(kMaxIconSize), ")"});
  return base::StrCat(
      {"Type error for parameter options (Error processing size: Integer ",
       base::NumberToString(*size), " is too ", bound,
       ") for downloads.getFileIcon."});
}

// The error of download()'s options, in Firefox's order. What Chromium refuses
// and Firefox takes, such as a Referer header, keeps Chromium's error.
std::string DownloadOptionsError(const base::DictValue& options) {
  const std::string* url = options.FindString("url");
  if (url && !GURL(*url).is_valid()) {
    return base::StrCat(
        {"Type error for parameter options (Error processing url: ", *url,
         " is not a valid URL.) for downloads.download."});
  }
  if (const std::string* filename = options.FindString("filename")) {
    // Chromium puts "_" for "%" itself.
    std::string name;
    base::ReplaceChars(*filename, "%", "_", &name);
    const base::FilePath path = base::FilePath::FromUTF8Unsafe(name);
    if (path.empty()) {
      return "filename must not be empty";
    }
    if (path.IsAbsolute()) {
      return "filename must not be an absolute path";
    }
    if (path.ReferencesParent()) {
      return "filename must not contain back-references (..)";
    }
    if (!net::IsSafePortableRelativePath(path)) {
      return "filename must not contain illegal characters";
    }
  }
  if (const base::ListValue* headers = options.FindList("headers")) {
    for (const base::Value& header : *headers) {
      // The arguments aren't validated yet: Chromium refuses a wrong type.
      const std::string* name =
          header.is_dict() ? header.GetDict().FindString("name") : nullptr;
      if (name && !base::EqualsCaseInsensitiveASCII(*name, "referer") &&
          !base::EqualsCaseInsensitiveASCII(*name, "user-agent") &&
          !net::HttpUtil::IsSafeHeader(*name, /*value=*/"")) {
        return "Forbidden request header name";
      }
    }
  }
  return std::string();
}

// The error of search()'s and erase()'s query.
std::string QueryError(const base::DictValue& query) {
  DownloadQuery unused;
  const base::Value* filename_regex = query.Find("filenameRegex");
  if (filename_regex &&
      !unused.AddFilter(DownloadQuery::FILTER_FILENAME_REGEX,
                        *filename_regex)) {
    return "Invalid filenameRegex: invalid regular expression";
  }
  const base::Value* url_regex = query.Find("urlRegex");
  if (url_regex &&
      !unused.AddFilter(DownloadQuery::FILTER_ORIGINAL_URL_REGEX, *url_regex)) {
    return "Invalid urlRegex: invalid regular expression";
  }

  const base::ListValue* order_by = query.FindList("orderBy");
  if (!order_by) {
    return std::string();
  }
  for (const base::Value& term : *order_by) {
    if (!term.is_string()) {
      return std::string();
    }
    std::string_view field = term.GetString();
    if (base::StartsWith(field, "-")) {
      field.remove_prefix(1);
    }
    if (!std::ranges::contains(kItemFields, field)) {
      return base::StrCat({"Invalid orderBy field ", field});
    }
  }
  return std::string();
}

}  // namespace

std::string FirefoxDownloadError(
    const Extension* extension,
    std::string_view function_name,
    const base::ListValue& args,
    bool user_gesture,
    base::FunctionRef<DownloadItem*(int)> get_download) {
  if (!extension || !IsFirefoxAddOn(*extension) || args.empty()) {
    return std::string();
  }

  if (function_name == "downloads.search" ||
      function_name == "downloads.erase") {
    return args[0].is_dict() ? QueryError(args[0].GetDict()) : std::string();
  }

  if (function_name == "downloads.download") {
    return args[0].is_dict() ? DownloadOptionsError(args[0].GetDict())
                             : std::string();
  }
  if (function_name == "downloads.getFileIcon") {
    std::string error = IconSizeError(args);
    if (!error.empty()) {
      return error;
    }
  } else if (function_name != "downloads.pause" &&
             function_name != "downloads.resume" &&
             function_name != "downloads.cancel" &&
             function_name != "downloads.removeFile" &&
             function_name != "downloads.open" &&
             function_name != "downloads.show") {
    return std::string();
  }

  if (function_name == "downloads.open" && !user_gesture) {
    return download_extension_errors::kUserGesture;
  }

  // These take the download's ID first.
  if (!args[0].is_int()) {
    return std::string();
  }
  std::string id = base::NumberToString(args[0].GetInt());
  const DownloadItem* item = get_download(args[0].GetInt());
  if (!item) {
    return base::StrCat({"Invalid download id ", id});
  }

  base::DictValue values = FirefoxDownloadState(*item);
  const std::string& state = *values.FindString("state");
  bool complete = state == "complete";
  if (function_name == "downloads.pause" && state != "in_progress") {
    return base::StrCat({"Download ", id,
                         " cannot be paused since it is in state ", state});
  }
  if (function_name == "downloads.resume" && !*values.FindBool("canResume")) {
    return base::StrCat({"Download ", id, " cannot be resumed"});
  }
  if (function_name == "downloads.cancel" && complete) {
    return base::StrCat({"Download ", id, " is already complete"});
  }
  if (function_name == "downloads.removeFile" && !complete) {
    return base::StrCat({"Cannot remove incomplete download id ", id});
  }
  if (function_name == "downloads.open" && !complete) {
    return "Download has not completed.";
  }
  return std::string();
}

}  // namespace extensions
