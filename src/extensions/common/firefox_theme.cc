// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/common/firefox_theme.h"

#include <string>
#include <string_view>

#include "base/containers/fixed_flat_set.h"
#include "base/files/file_path.h"
#include "extensions/common/extension.h"
#include "extensions/common/extension_resource.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/manifest.h"
#include "extensions/common/manifest_constants.h"

namespace extensions {

const base::DictValue* GetFirefoxTheme(const Extension& extension) {
  return IsFirefoxAddOn(extension)
             ? extension.manifest()->FindDictPath(manifest_keys::kTheme)
             : nullptr;
}

const base::DictValue* GetFirefoxDarkTheme(const Extension& extension) {
  return GetFirefoxTheme(extension)
             ? extension.manifest()->FindDictPath("dark_theme")
             : nullptr;
}

std::string FirefoxThemeError(const Extension& extension) {
  if (!GetFirefoxTheme(extension)) {
    return std::string();
  }
  // Firefox's ManifestBase and ThemeManifest, and what Chromium itself writes
  // into the manifest of an add-on it installs or loads.
  constexpr auto kThemeKeys = base::MakeFixedFlatSet<std::string_view>(
      {"applications", "author", "browser_specific_settings", "dark_theme",
       "default_locale", "description", "developer", "homepage_url", "icons",
       "install_origins", "manifest_version", "name", "short_name", "theme",
       "theme_experiment", "version", manifest_keys::kCurrentLocale,
       manifest_keys::kDifferentialFingerprint, manifest_keys::kPublicKey});
  for (const auto [key, value] : *extension.manifest()->value()) {
    if (!kThemeKeys.contains(key)) {
      return "Unexpected property \"" + key + "\"";
    }
  }
  return std::string();
}

std::optional<base::DictValue> FirefoxThemeForChromium(
    const Extension& extension) {
  const base::DictValue* theme = GetFirefoxTheme(extension);
  if (!theme) {
    return std::nullopt;
  }
  base::DictValue result;
  const std::string* image =
      theme->FindStringByDottedPath("images.theme_frame");
  if (!image) {
    return result;
  }
  // Chromium reads PNG files. An install saves the other formats again as PNG,
  // except SVG, which it can't decode and ThemeAPI gets drawn. An unpacked
  // theme's files stay as they are.
  const base::FilePath path = extension.GetResource(*image).relative_path();
  const bool is_png = path.MatchesExtension(FILE_PATH_LITERAL(".png"));
  const bool is_svg = path.MatchesExtension(FILE_PATH_LITERAL(".svg"));
  const bool unpacked = Manifest::IsUnpackedLocation(extension.location());
  if (is_png || (!is_svg && !unpacked)) {
    result.SetByDottedPath("images.theme_frame", *image);
  }
  return result;
}

}  // namespace extensions
