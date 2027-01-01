// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/firefox_native_manifests.h"

#include "build/build_config.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_gecko_id.h"
#include "extensions/common/manifest.h"

#if BUILDFLAG(IS_WIN)
#include <windows.h>

#include <utility>

#include "base/logging.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "base/win/registry.h"
#elif !BUILDFLAG(IS_ANDROID)
#include "base/environment.h"
#include "base/files/file_util.h"
#endif

namespace extensions {

std::string OwnGeckoId(const Extension& add_on) {
  // The running package's own flag, which only the .xpi installer sets, once
  // the signature checks out: an unsigned add-on may keep running while its
  // signed update waits.
  const bool is_signed =
      (add_on.creation_flags() & Extension::SIGNED_FIREFOX_XPI) != 0;
  if (!is_signed && !Manifest::IsUnpackedLocation(add_on.location())) {
    return std::string();
  }
  return std::string(GeckoId(*add_on.manifest()->value()));
}

#if BUILDFLAG(IS_WIN)
// The registry has one: the first one there.
std::vector<base::FilePath> FirefoxNativeManifestPaths(
    FirefoxNativeManifest type,
    const std::string& name,
    bool allow_user_level) {
  const std::wstring subkey =
      base::StrCat({L"Software\\Mozilla\\",
                    type == FirefoxNativeManifest::kNativeApplication
                        ? L"NativeMessagingHosts\\"
                        : L"ManagedStorage\\",
                    base::UTF8ToWide(name)});
  const std::pair<HKEY, REGSAM> places[] = {
      {HKEY_CURRENT_USER, KEY_WOW64_64KEY},
      {HKEY_LOCAL_MACHINE, KEY_WOW64_32KEY},
      {HKEY_LOCAL_MACHINE, KEY_WOW64_64KEY},
  };
  for (const auto& [root, view] : places) {
    if (root == HKEY_CURRENT_USER && !allow_user_level) {
      continue;
    }
    base::win::RegKey key;
    std::wstring path;
    if (key.Open(root, subkey.c_str(), KEY_QUERY_VALUE | view) ==
            ERROR_SUCCESS &&
        key.ReadValue(nullptr, &path) == ERROR_SUCCESS && !path.empty()) {
      const base::FilePath manifest =
          base::FilePath(path).NormalizePathSeparators();
      // A relative one would be looked for in the browser's working directory.
      if (manifest.IsAbsolute()) {
        return {manifest};
      }
      LOG(WARNING) << name << " is registered with a relative path.";
      return {};
    }
  }
  return {};
}
#elif BUILDFLAG(IS_ANDROID)
std::vector<base::FilePath> FirefoxNativeManifestPaths(
    FirefoxNativeManifest type,
    const std::string& name,
    bool allow_user_level) {
  return {};
}
#else
std::vector<base::FilePath> FirefoxNativeManifestPaths(
    FirefoxNativeManifest type,
    const std::string& name,
    bool allow_user_level) {
  std::vector<base::FilePath> folders;
  if (allow_user_level) {
    const base::FilePath home = base::GetHomeDir();
    base::FilePath config(
        base::Environment::Create()->GetVar("XDG_CONFIG_HOME").value_or(""));
    // The XDG specification has a relative path ignored.
    if (!config.IsAbsolute()) {
      config = home.Append(".config");
    }
    folders.push_back(config.Append("mozilla"));
    folders.push_back(home.Append(".mozilla"));
  }
  // A build of Firefox reads one of them, the one its distribution uses.
  folders.emplace_back("/usr/lib64/mozilla");
  folders.emplace_back("/usr/lib/mozilla");

  std::vector<base::FilePath> paths;
  for (const base::FilePath& folder : folders) {
    paths.push_back(
        folder
            .Append(type == FirefoxNativeManifest::kNativeApplication
                        ? "native-messaging-hosts"
                        : "managed-storage")
            .Append(name + ".json"));
  }
  return paths;
}
#endif

}  // namespace extensions
