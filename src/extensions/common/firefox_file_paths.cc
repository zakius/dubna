// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/common/firefox_file_paths.h"

#include <stdint.h>

#include <algorithm>
#include <memory>
#include <optional>
#include <vector>

#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/json/json_writer.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/values.h"
#include "build/build_config.h"
#include "extensions/common/api/content_scripts.h"
#include "extensions/common/extension.h"
#include "extensions/common/extension_resource.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/install_warning.h"
#include "extensions/common/manifest.h"
#include "extensions/common/manifest_constants.h"
#include "extensions/common/manifest_handler.h"
#include "extensions/common/manifest_handlers/content_scripts_handler.h"
#include "extensions/common/user_script.h"
#include "extensions/common/utils/content_script_utils.h"
#include "extensions/strings/grit/extensions_strings.h"
#include "ui/base/l10n/l10n_util.h"
#include "url/gurl.h"

namespace extensions {

namespace {

// The keys whose handlers check only that the files they name are there.
// "side_panel"'s handler reads Firefox's "sidebar_action" in oganesson.
constexpr std::string_view kKeysWithFiles[] = {
    manifest_keys::kIcons,         manifest_keys::kAction,
    manifest_keys::kBrowserAction, manifest_keys::kPageAction,
    "side_panel",
};

// Why a value isn't a path of Firefox's ExtensionFileUrl type: a string with
// something other than spaces in it ("pattern": "\\S") that isn't an
// absolute URL ("format": "strictRelativeUrl").
enum class FileUrlProblem { kNone, kNotString, kBlank, kAbsolute };

FileUrlProblem CheckFileUrl(const base::Value& value) {
  if (!value.is_string()) {
    return FileUrlProblem::kNotString;
  }
  const std::string& path = value.GetString();
  if (base::TrimWhitespaceASCII(path, base::TRIM_ALL).empty()) {
    return FileUrlProblem::kBlank;
  }
  if (path.starts_with("//") || GURL(path).is_valid()) {
    return FileUrlProblem::kAbsolute;
  }
  return FileUrlProblem::kNone;
}

// JSON.stringify(), as Firefox's messages quote a value.
std::string Json(const base::Value& value) {
  return base::WriteJson(value).value_or(std::string());
}

// Firefox's message for `value` with `problem`.
std::string FileUrlMessage(FileUrlProblem problem, const base::Value& value) {
  switch (problem) {
    case FileUrlProblem::kNotString:
      return base::StrCat({"Expected string instead of ", Json(value)});
    case FileUrlProblem::kBlank:
      return base::StrCat({"String ", Json(value), " must match /\\S/"});
    case FileUrlProblem::kAbsolute:
      return base::StrCat(
          {"SyntaxError: String ", Json(value), " must be a relative URL"});
    case FileUrlProblem::kNone:
      break;
  }
  return std::string();
}

// What a value with `problem` must do instead, in Firefox's message for a
// value of several types.
std::string FileUrlChoice(FileUrlProblem problem) {
  switch (problem) {
    case FileUrlProblem::kNotString:
      return "be a string value";
    case FileUrlProblem::kBlank:
      return "match the pattern /\\S/";
    case FileUrlProblem::kAbsolute:
      return "match the format \"strictRelativeUrl\"";
    case FileUrlProblem::kNone:
      break;
  }
  return std::string();
}

// Firefox's error for the manifest's "icons", an object of paths, or empty.
std::string IconsError(const base::Value& icons) {
  if (!icons.is_dict()) {
    return base::StrCat(
        {"Error processing icons: Expected object instead of ", Json(icons)});
  }
  for (const auto item : icons.GetDict()) {
    FileUrlProblem problem = CheckFileUrl(item.second);
    if (problem != FileUrlProblem::kNone) {
      return base::StrCat({"Error processing icons.", item.first, ": ",
                           FileUrlMessage(problem, item.second)});
    }
  }
  return std::string();
}

// Firefox's error for `icon`, the default_icon of the action `key`, an
// object of paths or a path (Firefox's IconPath), or empty.
std::string DefaultIconError(std::string_view key, const base::Value& icon) {
  std::string target =
      base::StrCat({"Error processing ", key, ".default_icon: "});
  if (icon.is_dict()) {
    for (const auto item : icon.GetDict()) {
      FileUrlProblem problem = CheckFileUrl(item.second);
      if (problem != FileUrlProblem::kNone) {
        return base::StrCat({target, "Value must either: .", item.first,
                             " must ", FileUrlChoice(problem),
                             ", or be a string value"});
      }
    }
    return std::string();
  }
  FileUrlProblem problem = CheckFileUrl(icon);
  if (problem == FileUrlProblem::kNone) {
    return std::string();
  }
  return base::StrCat({target, "Value ", Json(icon),
                       " must either: be an object value, or ",
                       FileUrlChoice(problem)});
}

// The first of Firefox's icon path errors in `manifest`, or empty.
std::string FirefoxIconPathError(const Manifest& manifest) {
  const base::DictValue& value = *manifest.value();
  const base::Value* icons = value.Find(manifest_keys::kIcons);
  if (icons) {
    std::string error = IconsError(*icons);
    if (!error.empty()) {
      return error;
    }
  }
  // Firefox ignores the action of the other manifest version.
  std::vector<std::string_view> actions = {manifest_keys::kPageAction};
  if (manifest.manifest_version() < 3) {
    actions.push_back(manifest_keys::kBrowserAction);
  } else {
    actions.push_back(manifest_keys::kAction);
  }
#if !BUILDFLAG(IS_ANDROID)
  // Firefox for Android has no sidebar.
  actions.push_back("sidebar_action");
#endif
  for (std::string_view key : actions) {
    const base::DictValue* action = value.FindDict(key);
    const base::Value* icon = action ? action->Find("default_icon") : nullptr;
    if (!icon) {
      continue;
    }
    std::string error = DefaultIconError(key, *icon);
    if (!error.empty()) {
      return error;
    }
  }
  return std::string();
}

}  // namespace

bool CheckFirefoxIconPaths(const Extension& extension, std::u16string* error) {
  if (!IsFirefoxAddOn(extension)) {
    return true;
  }
  std::string icon_error = FirefoxIconPathError(*extension.manifest());
  if (icon_error.empty()) {
    return true;
  }
  *error = base::UTF8ToUTF16(base::StrCat({"Reading manifest: ", icon_error}));
  return false;
}

std::string_view FirefoxResourcePath(const Extension& extension,
                                     std::string_view path) {
  std::string_view trimmed = base::TrimWhitespaceASCII(path, base::TRIM_ALL);
  if (trimmed.size() == path.size() || !IsFirefoxAddOn(extension)) {
    return path;
  }
  return trimmed;
}

bool FirefoxLoadsWithoutFile(const Extension& extension,
                             const ManifestHandler& handler,
                             std::string* error,
                             std::vector<InstallWarning>* warnings) {
  if (!IsFirefoxAddOn(extension)) {
    return false;
  }
  for (const char* key : handler.Keys()) {
    if (std::ranges::find(kKeysWithFiles, std::string_view(key)) !=
        std::end(kKeysWithFiles)) {
      warnings->emplace_back(*error);
      error->clear();
      return true;
    }
  }
  return false;
}

UserScriptList FirefoxContentScriptsWithFiles(
    const Extension& extension,
    std::vector<InstallWarning>* warnings) {
  const ExtensionResource::SymlinkPolicy symlink_policy =
      script_parsing::GetSymlinkPolicy(&extension);
  auto remove_missing = [&](UserScript::ContentList& files, int message_id) {
    std::erase_if(files, [&](const std::unique_ptr<UserScript::Content>& file) {
      if (base::PathExists(ExtensionResource::GetFilePath(
              file->extension_root(), file->relative_path(), symlink_policy))) {
        return false;
      }
      warnings->emplace_back(
          l10n_util::GetStringFUTF8(message_id,
                                    file->relative_path().LossyDisplayName()),
          api::content_scripts::ManifestKeys::kContentScripts);
      return true;
    });
  };
  UserScriptList scripts;
  for (const std::unique_ptr<UserScript>& script :
       ContentScriptsInfo::GetContentScripts(&extension)) {
    scripts.push_back(UserScript::CopyMetadataFrom(*script));
    remove_missing(scripts.back()->js_scripts(),
                   IDS_EXTENSION_LOAD_JAVASCRIPT_FAILED);
    remove_missing(scripts.back()->css_scripts(),
                   IDS_EXTENSION_LOAD_CSS_FAILED);
  }
  return scripts;
}

void RemoveMissingFirefoxImages(const Extension& extension,
                                const base::FilePath& extension_root,
                                std::set<base::FilePath>* image_paths) {
  if (!IsFirefoxAddOn(extension)) {
    return;
  }
  std::erase_if(*image_paths, [&](const base::FilePath& path) {
    std::optional<int64_t> size =
        base::GetFileSize(extension_root.Append(path));
    return size.value_or(0) == 0;
  });
}

}  // namespace extensions
