// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/common/firefox_manifest_warnings.h"

#include <algorithm>
#include <string>
#include <string_view>

#include "base/containers/span.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/values.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/firefox_data_collection.h"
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

// manifest.json: gecko's data_collection_permissions.
constexpr std::string_view kDataCollection[] = {
    "required",
    "optional",
    "has_previous_consent",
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

// Firefox gives a Manifest V3 add-on's pages no style of its own. A page that
// opens in a tab never had one, so Firefox doesn't warn of it.
void WarnBrowserStyle(const base::DictValue& manifest,
                      std::vector<InstallWarning>* warnings) {
  for (std::string_view key :
       {"options_ui", "action", "page_action", "sidebar_action"}) {
    const base::DictValue* object = manifest.FindDict(key);
    if (!object || !object->FindBool("browser_style").value_or(false) ||
        (key == "options_ui" &&
         object->FindBool("open_in_tab").value_or(false))) {
      continue;
    }
    warnings->emplace_back(
        base::StrCat({"Reading manifest: Warning processing ", key,
                      ".browser_style: \"browser_style:true\" is no longer "
                      "supported in Manifest Version 3."}),
        key, "browser_style");
  }
}

constexpr std::string_view kDataCollectionKey = "data_collection_permissions";

void WarnDataCollection(std::string_view path,
                        std::string_view text,
                        std::vector<InstallWarning>* warnings) {
  warnings->emplace_back(
      base::StrCat({"Reading manifest: Warning processing ", path, ": ", text}),
      path);
}

// Firefox's schema drops each value of the list `key`, "required" or
// "optional", of `declared` at the manifest's `parent`, that is neither a kind
// of data nor `other`, and warns of it.
void WarnDataCollectionValues(const base::DictValue& declared,
                              std::string_view parent,
                              std::string_view key,
                              std::string_view other,
                              std::vector<InstallWarning>* warnings) {
  const base::ListValue* list = declared.FindList(key);
  const std::string path = base::StrCat({parent, ".", key});
  for (size_t i = 0; list && i < list->size(); ++i) {
    const std::string* name = (*list)[i].GetIfString();
    if (!name || *name == other ||
        std::ranges::contains(kFirefoxCommonDataCollection, *name)) {
      continue;
    }
    WarnDataCollection(
        path,
        base::StrCat({"Error processing ", path, ".", base::NumberToString(i),
                      ": Value \"", *name, "\" must either: be one of [\"",
                      base::JoinString(kFirefoxCommonDataCollection, "\", \""),
                      "\"], or be one of [\"", other, "\"]"}),
        warnings);
  }
}

// Of the manifest's `gecko`, "browser_specific_settings.gecko" or the older
// "applications.gecko".
void WarnGecko(const base::DictValue& manifest,
               std::string_view gecko,
               std::vector<InstallWarning>* warnings) {
  WarnUnexpectedAt(manifest, gecko, kGecko, warnings);
  const std::string path = base::StrCat({gecko, ".", kDataCollectionKey});
  const base::DictValue* declared = manifest.FindDictByDottedPath(path);
  if (!declared) {
    return;
  }
  WarnUnexpected(*declared, path, kDataCollection, warnings);
  WarnDataCollectionValues(*declared, path, "required",
                           kFirefoxNoDataCollection, warnings);
  WarnDataCollectionValues(*declared, path, "optional", kFirefoxTechnicalData,
                           warnings);
  const base::ListValue* required = declared->FindList("required");
  if (required && required->contains(kFirefoxNoDataCollection) &&
      std::ranges::any_of(*required, [](const base::Value& name) {
        return name.is_string() &&
               std::ranges::contains(kFirefoxCommonDataCollection,
                                     name.GetString());
      })) {
    WarnDataCollection(
        base::StrCat({path, ".required"}),
        "Data collection permission \"none\" is ignored because other data "
        "collection permissions have been specified. Either remove \"none\" "
        "from the required list, or do not include other required data "
        "collection permissions.",
        warnings);
  }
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
    WarnBrowserStyle(value, warnings);
  }
  WarnGecko(value, "browser_specific_settings.gecko", warnings);
  WarnUnexpectedAt(value, "browser_specific_settings.gecko_android",
                   kGeckoAndroid, warnings);
  if (manifest_version < 3) {
    WarnGecko(value, "applications.gecko", warnings);
  }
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

  if (value.FindDict("chrome_settings_overrides")) {
    std::erase_if(*warnings, [](const InstallWarning& warning) {
      return warning.key == "chrome_settings_overrides";
    });
  }

  // Firefox checks the name after its schema.
  AddFirefoxNameWarning(manifest, warnings);
}

}  // namespace extensions
