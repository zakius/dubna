// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/common/firefox_gecko_id.h"

#include <initializer_list>
#include <set>
#include <string>
#include <string_view>

#include "base/hash/sha1.h"
#include "base/no_destructor.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/synchronization/lock.h"
#include "base/thread_annotations.h"
#include "components/crx_file/id_util.h"
#include "extensions/common/constants.h"
#include "url/firefox_url.h"
#include "url/gurl.h"

namespace extensions {

namespace {

// Firefox's pattern for an add-on ID, case-insensitive:
// \{[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}\} or
// [a-z0-9-._]*@[a-z0-9-._]+
bool IsGeckoId(std::string_view id) {
  if (id.size() == 38 && id.front() == '{' && id.back() == '}') {
    for (size_t i = 1; i < 37; ++i) {
      const bool dash = i == 9 || i == 14 || i == 19 || i == 24;
      if (dash ? id[i] != '-' : !base::IsHexDigit(id[i])) {
        return false;
      }
    }
    return true;
  }
  const size_t at = id.find('@');
  if (at == std::string_view::npos || at + 1 == id.size()) {
    return false;
  }
  for (size_t i = 0; i < id.size(); ++i) {
    const char c = id[i];
    if (i != at && !base::IsAsciiAlphaNumeric(c) && c != '-' && c != '.' &&
        c != '_') {
      return false;
    }
  }
  return true;
}

struct Folders {
  base::Lock lock;
  std::set<base::FilePath> paths GUARDED_BY(lock);
};

// The folders that KeepFolderId() named. Loads run on the UI thread and on
// the extension file task runner.
Folders& KeptFolders() {
  static base::NoDestructor<Folders> folders;
  return *folders;
}

// Gives a file of the add-on at `url`, or each one in a list or a dictionary,
// its moz-extension: address.
void ShowFiles(base::Value* files, const GURL& url) {
  if (!files) {
    return;
  }
  if (std::string* file = files->GetIfString(); file && !file->empty()) {
    const GURL address = url.Resolve(*file);
    if (address.SchemeIs(kExtensionScheme)) {
      *file = base::StrCat(
          {url::kFirefoxAddOnScheme,
           std::string_view(address.spec())
               .substr(std::string_view(kExtensionScheme).size())});
    }
  } else if (base::ListValue* list = files->GetIfList()) {
    for (base::Value& item : *list) {
      ShowFiles(&item, url);
    }
  } else if (base::DictValue* dict = files->GetIfDict()) {
    for (auto [key, item] : *dict) {
      ShowFiles(&item, url);
    }
  }
}

// Does so for the files at `keys` of each dictionary in `items`.
void ShowFilesOfEach(base::ListValue* items,
                     std::initializer_list<std::string_view> keys,
                     const GURL& url) {
  if (!items) {
    return;
  }
  for (base::Value& item : *items) {
    for (std::string_view key : keys) {
      ShowFiles(item.is_dict() ? item.GetDict().Find(key) : nullptr, url);
    }
  }
}

}  // namespace

ExtensionId ExtensionIdFromGeckoId(std::string_view gecko_id) {
  if (!IsGeckoId(gecko_id)) {
    return ExtensionId();
  }
  return crx_file::id_util::GenerateId(gecko_id);
}

std::string_view GeckoId(const base::DictValue& manifest) {
  for (const char* path :
       {"browser_specific_settings.gecko.id", "applications.gecko.id"}) {
    if (const std::string* gecko_id = manifest.FindStringByDottedPath(path)) {
      return IsGeckoId(*gecko_id) ? std::string_view(*gecko_id)
                                  : std::string_view();
    }
  }
  return std::string_view();
}

std::string FirefoxRedirectUrl(const base::DictValue& manifest) {
  const auto id = GeckoId(manifest);
  if (id.empty()) {
    return {};
  }
  return "https://" + base::HexEncodeLower(base::SHA1HashString(id)) +
         ".extensions.allizom.org/";
}

base::DictValue FirefoxRuntimeManifest(const base::DictValue& manifest,
                                       const GURL& url) {
  base::DictValue result = manifest.Clone();
  for (const char* path :
       {"background.page", "background.scripts", "background.service_worker",
        "icons", "options_page", "options_ui.page", "devtools_page",
        "chrome_url_overrides", "user_scripts.api_script",
        "sidebar_action.default_icon", "sidebar_action.default_panel"}) {
    ShowFiles(result.FindByDottedPath(path), url);
  }
  for (const char* key : {"action", "browser_action", "page_action"}) {
    if (base::DictValue* action = result.FindDict(key)) {
      ShowFiles(action->Find("default_icon"), url);
      ShowFiles(action->Find("default_popup"), url);
      ShowFilesOfEach(action->FindList("theme_icons"), {"light", "dark"}, url);
    }
  }
  ShowFilesOfEach(result.FindList("content_scripts"), {"js", "css"}, url);
  if (result.FindInt("manifest_version").value_or(2) >= 3) {
    result.Remove("applications");
  }
  const base::DictValue* settings =
      manifest.FindDict("browser_specific_settings");
  if (settings && settings->FindDict("gecko")) {
    result.Set("applications", settings->Clone());
  }
  return result;
}

ExtensionId ExtensionIdFromManifest(const base::DictValue& manifest,
                                    const base::FilePath& path) {
  {
    base::AutoLock lock(KeptFolders().lock);
    if (KeptFolders().paths.contains(path)) {
      return ExtensionId();
    }
  }
  return ExtensionIdFromGeckoId(GeckoId(manifest));
}

void KeepFolderId(const base::FilePath& path, const ExtensionId& installed_id) {
  if (installed_id == crx_file::id_util::GenerateIdForPath(path)) {
    base::AutoLock lock(KeptFolders().lock);
    KeptFolders().paths.insert(path);
  }
}

}  // namespace extensions
