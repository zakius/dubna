// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/common/firefox_manifest_warnings.h"

#include <algorithm>
#include <string>
#include <string_view>

#include "base/containers/span.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/values.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/firefox_version.h"
#include "extensions/common/install_warning.h"
#include "extensions/common/manifest.h"

namespace extensions {

namespace {

// The properties of the objects that Firefox's schemas
// (toolkit/components/extensions/schemas/ and
// browser/components/extensions/schemas/) give
// "additionalProperties": {"$ref": "UnrecognizedProperty"}.

// manifest.json: FirefoxSpecificProperties.
constexpr std::string_view kGecko[] = {
    "id",
    "update_url",
    "strict_min_version",
    "strict_max_version",
    "admin_install_only",
    "data_collection_permissions",
};

// manifest.json: GeckoAndroidSpecificProperties.
constexpr std::string_view kGeckoAndroid[] = {
    "strict_min_version",
    "strict_max_version",
};

// manifest.json: WebExtensionManifest's background.
constexpr std::string_view kBackground[] = {
    "service_worker", "page",       "scripts",
    "type",           "persistent", "preferred_environment",
};

// browser_action.json: ActionManifest.
constexpr std::string_view kAction[] = {
    "default_title", "default_icon",  "theme_icons",
    "default_popup", "browser_style", "default_area",
};

// commands.json: each entry of commands.
constexpr std::string_view kCommand[] = {
    "suggested_key",
    "description",
};

// page_action.json: page_action.
constexpr std::string_view kPageAction[] = {
    "default_title", "default_icon", "default_popup", "browser_style",
    "show_matches",  "hide_matches", "pinned",
};

// manifest.json: ContentScript.
constexpr std::string_view kContentScript[] = {
    "matches",
    "exclude_matches",
    "include_globs",
    "exclude_globs",
    "css",
    "css_origin",
    "js",
    "all_frames",
    "match_about_blank",
    "match_origin_as_fallback",
    "run_at",
    "world",
};

constexpr std::string_view kTheme[] = {"images", "colors", "properties"};

constexpr std::string_view kWebAccessibleResource[] = {
    "extension_ids", "matches", "resources", "use_dynamic_url"};

// The manifest's keys that Firefox's schemas give only to Manifest V2
// ("max_manifest_version": 2) and only to Manifest V3 and later
// ("min_manifest_version": 3).
constexpr std::string_view kManifestV2Keys[] = {
    "applications", "browser_action", "user_scripts"};
constexpr std::string_view kManifestV3Keys[] = {"action", "host_permissions",
                                                "optional_host_permissions"};

// Firefox's warning for each of `keys` in the manifest, keys of the other
// manifest version, which Firefox then ignores, in place of Chromium's for the
// same key ("'browser_action' requires manifest version of 2 or lower.").
void WarnUnsupported(const base::DictValue& manifest,
                     base::span<const std::string_view> keys,
                     int manifest_version,
                     std::vector<InstallWarning>* warnings) {
  for (std::string_view key : keys) {
    if (!manifest.contains(key)) {
      continue;
    }
    std::erase_if(*warnings, [key](const InstallWarning& warning) {
      return warning.key == key;
    });
    warnings->emplace_back(
        base::StrCat({"Reading manifest: Property \"", key,
                      "\" is unsupported in Manifest Version ",
                      base::NumberToString(manifest_version)}),
        key);
  }
}

// Firefox's UnrecognizedProperty deprecation warning, of each property of
// `object`, the manifest's `path`, that isn't one of `known`.
void WarnUnexpected(const base::DictValue& object,
                    std::string_view path,
                    base::span<const std::string_view> known,
                    std::vector<InstallWarning>* warnings) {
  for (const auto item : object) {
    if (std::ranges::contains(known, item.first)) {
      continue;
    }
    warnings->emplace_back(
        base::StrCat({"Reading manifest: Warning processing ", path, ".",
                      item.first,
                      ": An unexpected property was found in the WebExtension "
                      "manifest."}),
        path, item.first);
  }
}

void WarnUnexpectedAt(const base::DictValue& manifest,
                      std::string_view path,
                      base::span<const std::string_view> known,
                      std::vector<InstallWarning>* warnings) {
  const base::DictValue* object = manifest.FindDictByDottedPath(path);
  if (object) {
    WarnUnexpected(*object, path, known, warnings);
  }
}

// checkRequiredManifestBackgroundKeys() of Firefox's Schemas.sys.mjs, with
// background service workers enabled, as this browser runs them.
void WarnEmptyBackground(const base::DictValue& manifest,
                         std::vector<InstallWarning>* warnings) {
  const base::DictValue* background = manifest.FindDict("background");
  if (!background) {
    return;
  }
  const base::ListValue* scripts = background->FindList("scripts");
  std::string_view text;
  if (scripts && scripts->empty()) {
    text = "background.scripts is empty.";
  } else if (!background->contains("scripts") &&
             !background->contains("page") &&
             !background->contains("service_worker")) {
    text =
        "background requires at least one of \"service_worker\", \"scripts\" "
        "or \"page\".";
  } else {
    return;
  }
  warnings->emplace_back(
      base::StrCat({"Reading manifest: Warning processing background: ", text}),
      "background");
}

}  // namespace

void AddFirefoxManifestWarnings(const Manifest& manifest,
                                std::vector<InstallWarning>* warnings) {
  if (!IsFirefoxAddOn(manifest)) {
    return;
  }
  const base::DictValue& value = *manifest.value();
  AddFirefoxVersionWarning(manifest, warnings);
  int manifest_version = manifest.manifest_version();
  if (manifest_version < 3) {
    WarnUnsupported(value, kManifestV3Keys, manifest_version, warnings);
  } else {
    WarnUnsupported(value, kManifestV2Keys, manifest_version, warnings);
  }
  WarnUnexpectedAt(value, "browser_specific_settings.gecko", kGecko, warnings);
  WarnUnexpectedAt(value, "browser_specific_settings.gecko_android",
                   kGeckoAndroid, warnings);
  WarnUnexpectedAt(value, "background", kBackground, warnings);
  WarnEmptyBackground(value, warnings);
  // Firefox's schema has browser_action up to Manifest V2 and action from V3.
  const char* action = manifest_version < 3 ? "browser_action" : "action";
  WarnUnexpectedAt(value, action, kAction, warnings);

  const base::DictValue* commands = value.FindDict("commands");
  if (commands) {
    for (const auto item : *commands) {
      if (item.second.is_dict()) {
        WarnUnexpected(item.second.GetDict(),
                       base::StrCat({"commands.", item.first}), kCommand,
                       warnings);
      }
    }
  }

  WarnUnexpectedAt(value, "page_action", kPageAction, warnings);
  WarnUnexpectedAt(value, "theme", kTheme, warnings);

  const base::ListValue* scripts = value.FindList("content_scripts");
  for (size_t i = 0; scripts && i < scripts->size(); ++i) {
    if ((*scripts)[i].is_dict()) {
      WarnUnexpected(
          (*scripts)[i].GetDict(),
          base::StrCat({"content_scripts.", base::NumberToString(i)}),
          kContentScript, warnings);
    }
  }

  // Strings in Manifest V2.
  const base::ListValue* resources = value.FindList("web_accessible_resources");
  for (size_t i = 0; resources && i < resources->size(); ++i) {
    if ((*resources)[i].is_dict()) {
      WarnUnexpected(
          (*resources)[i].GetDict(),
          base::StrCat({"web_accessible_resources.", base::NumberToString(i)}),
          kWebAccessibleResource, warnings);
    }
  }

  const base::DictValue* overrides =
      value.FindDict("chrome_settings_overrides");
  if (overrides && overrides->Find("search_provider") &&
      !overrides->Find("homepage")) {
    std::erase_if(*warnings, [](const InstallWarning& warning) {
      return warning.key == "chrome_settings_overrides";
    });
  }

  // Firefox checks the name after its schema.
  AddFirefoxNameWarning(manifest, warnings);
}

}  // namespace extensions
