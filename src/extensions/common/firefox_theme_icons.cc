// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/common/firefox_theme_icons.h"

#include <optional>
#include <string>

#include "base/files/file_path.h"
#include "base/values.h"
#include "extensions/common/api/extension_action/action_info.h"
#include "extensions/common/extension.h"
#include "extensions/common/extension_resource.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/manifest.h"
#include "extensions/common/manifest_constants.h"
#include "extensions/common/manifest_handler_helpers.h"
#include "extensions/common/manifest_handlers/icons_handler.h"

namespace extensions {

namespace {

// The size that Firefox gives a default_icon that is one path.
constexpr int kOnePathSize = 19;

// The path that ExtensionIconSet has for `path`, or an empty one when it isn't
// an image in the add-on.
std::string IconPath(const Extension& extension, const std::string* path) {
  if (!path) {
    return std::string();
  }
  const base::FilePath file = extension.GetResource(*path).relative_path();
  return manifest_handler_helpers::IsIconMimeTypeValid(file)
             ? file.AsUTF8Unsafe()
             : std::string();
}

}  // namespace

FirefoxThemeIcons::FirefoxThemeIcons() = default;
FirefoxThemeIcons::FirefoxThemeIcons(const FirefoxThemeIcons&) = default;
FirefoxThemeIcons::~FirefoxThemeIcons() = default;

FirefoxThemeIcons GetFirefoxThemeIcons(const Extension& extension,
                                       const ActionInfo& action) {
  FirefoxThemeIcons icons;
  if (!IsFirefoxAddOn(extension) || action.type == ActionInfo::Type::kPage) {
    return icons;
  }
  const base::DictValue* manifest =
      extension.manifest()->available_values().FindDict(
          ActionInfo::GetManifestKeyForActionType(action.type));
  const base::ListValue* theme_icons =
      manifest ? manifest->FindList("theme_icons") : nullptr;
  if (!theme_icons) {
    return icons;
  }

  const bool one_path = manifest->FindString(manifest_keys::kActionDefaultIcon);
  const ExtensionIconSet& default_icon = action.default_icon.empty()
                                             ? IconsInfo::GetIcons(&extension)
                                             : action.default_icon;
  for (const auto& [size, path] : default_icon.map()) {
    icons.dark.Add(one_path ? kOnePathSize : size, path);
  }
  icons.light = icons.dark;

  for (const base::Value& value : *theme_icons) {
    const base::DictValue* icon = value.GetIfDict();
    if (!icon) {
      continue;
    }
    const std::optional<int> size = icon->FindInt("size");
    const std::string dark = IconPath(extension, icon->FindString("dark"));
    const std::string light = IconPath(extension, icon->FindString("light"));
    if (size && *size > 0 && !dark.empty() && !light.empty()) {
      icons.dark.Add(*size, dark);
      icons.light.Add(*size, light);
    }
  }
  return icons;
}

}  // namespace extensions
