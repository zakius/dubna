// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/common/firefox_sidebar_icons.h"

#include <string>
#include <vector>

#include "base/files/file_path.h"
#include "base/values.h"
#include "build/build_config.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/manifest.h"
#include "extensions/common/manifest_handler_helpers.h"

namespace extensions {

ExtensionIconSet GetFirefoxSidebarIcons(const Extension& extension) {
  ExtensionIconSet icons;
#if !BUILDFLAG(IS_ANDROID)
  if (!IsFirefoxAddOn(extension)) {
    return icons;
  }
  const base::DictValue* sidebar =
      extension.manifest()->available_values().FindDict("sidebar_action");
  const base::Value* icon = sidebar ? sidebar->Find("default_icon") : nullptr;
  if (!icon) {
    return icons;
  }
  // One path is an icon for every size.
  ExtensionIconSet all;
  std::u16string error;
  std::vector<std::string> warnings;
  manifest_handler_helpers::LoadIconsFromDictionary(
      extension,
      icon->is_dict() ? icon->GetDict().Clone()
                      : base::DictValue().Set("16", icon->Clone()),
      &all, &error, &warnings);
  for (const auto& [size, path] : all.map()) {
    if (!base::FilePath::FromUTF8Unsafe(path).MatchesExtension(
            FILE_PATH_LITERAL(".svg"))) {
      icons.Add(size, path);
    }
  }
#endif
  return icons;
}

}  // namespace extensions
