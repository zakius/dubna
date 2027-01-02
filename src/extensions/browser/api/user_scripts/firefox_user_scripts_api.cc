// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/api/user_scripts/firefox_user_scripts_api.h"

#include <set>
#include <string_view>
#include <utility>

#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "extensions/browser/api/scripting/firefox_scripting.h"
#include "extensions/browser/extension_user_script_loader.h"
#include "extensions/browser/scripting_utils.h"
#include "extensions/common/api/scripting.h"
#include "extensions/common/user_script.h"

namespace extensions::firefox_user_scripts_api {

std::optional<std::string> CheckTarget(
    const ExtensionFunction& function,
    api::user_scripts::InjectionTarget& target) {
  api::scripting::InjectionTarget scripting_target;
  scripting_target.tab_id = target.tab_id;
  scripting_target.all_frames = target.all_frames;
  scripting_target.frame_ids = std::move(target.frame_ids);
  scripting_target.document_ids = std::move(target.document_ids);

  // The API checks a script's files itself.
  std::optional<std::vector<std::string>> no_files;
  std::optional<std::string> error = firefox_scripting::CheckInjection(
      function, "code", /*has_code=*/true, no_files, scripting_target);

  target.all_frames = scripting_target.all_frames;
  target.frame_ids = std::move(scripting_target.frame_ids);
  target.document_ids = std::move(scripting_target.document_ids);
  return error;
}

bool HasNoFrames(const api::user_scripts::InjectionTarget& target) {
  api::scripting::InjectionTarget scripting_target;
  scripting_target.frame_ids = target.frame_ids;
  scripting_target.document_ids = target.document_ids;
  return firefox_scripting::HasNoFrames(scripting_target);
}

std::optional<std::string> CheckIds(const std::vector<std::string>& ids) {
  std::set<std::string_view> seen;
  for (const std::string& id : ids) {
    if (id.empty() || id.starts_with('_')) {
      return "Invalid id for RegisteredUserScript.";
    }
    if (!seen.insert(id).second) {
      return base::StrCat({"Duplicate script id: ", id});
    }
  }
  return std::nullopt;
}

std::optional<std::string> CheckScripts(
    const ExtensionUserScriptLoader& loader,
    const std::vector<api::user_scripts::RegisteredUserScript>& scripts,
    bool is_update) {
  std::vector<std::string> ids;
  for (const auto& script : scripts) {
    ids.push_back(script.id);
  }
  if (auto error = CheckIds(ids)) {
    return error;
  }
  for (const auto& script : scripts) {
    std::optional<std::string> world_id = script.world_id;
    // What else the script has decides later whether it may have a world ID.
    std::string error;
    if (!IsValidWorldId(api::user_scripts::ExecutionWorld::kUserScript,
                        world_id, &error)) {
      return error;
    }
  }
  const std::set<std::string> registered =
      loader.GetDynamicScriptIDs(UserScript::Source::kDynamicUserScript);
  for (const std::string& id : ids) {
    if (registered.contains(scripting::AddPrefixToDynamicScriptId(
            id, UserScript::Source::kDynamicUserScript)) != is_update) {
      return base::StrCat(
          {"User script with id \"", id,
           is_update ? "\" does not exist." : "\" is already registered."});
    }
  }
  return std::nullopt;
}

bool IsValidWorldId(api::user_scripts::ExecutionWorld world,
                    std::optional<std::string>& world_id,
                    std::string* error) {
  if (!world_id || world_id->empty()) {
    world_id.reset();
    return true;
  }
  static constexpr size_t kMaxLength = 256;
  if (world_id->starts_with('_') ||
      base::UTF8ToUTF16(*world_id).length() > kMaxLength) {
    *error = base::StrCat({"Invalid worldId: ", *world_id});
    return false;
  }
  if (world == api::user_scripts::ExecutionWorld::kMain) {
    *error = "worldId cannot be used with MAIN world.";
    return false;
  }
  return true;
}

std::optional<std::string> PrepareScript(
    api::user_scripts::RegisteredUserScript& script) {
  if (script.matches && !script.matches->empty()) {
    return std::nullopt;
  }
  if (!script.include_globs || script.include_globs->empty()) {
    return "matches or includeGlobs must be specified.";
  }
  script.matches.emplace();
  return std::nullopt;
}

base::ListValue ScriptResults(
    const std::vector<api::user_scripts::RegisteredUserScript>& scripts) {
  base::ListValue results =
      api::user_scripts::GetScripts::Results::Create(scripts);
  for (base::Value& script : results[0].GetList()) {
    base::DictValue& values = script.GetDict();
    for (const char* key :
         {"matches", "excludeMatches", "includeGlobs", "excludeGlobs"}) {
      const base::ListValue* list = values.FindList(key);
      if (!list || list->empty()) {
        values.Set(key, base::Value());
      }
    }
    if (!values.contains("js")) {
      values.Set("js", base::ListValue());
    }
    if (!values.contains("worldId")) {
      values.Set("worldId", "");
    }
  }
  return results;
}

void RemoveUnknownIds(const ExtensionUserScriptLoader& loader,
                      std::vector<std::string>& ids) {
  std::set<std::string> known_ids =
      loader.GetDynamicScriptIDs(UserScript::Source::kDynamicUserScript);
  std::erase_if(ids, [&known_ids](const std::string& id) {
    return !known_ids.contains(scripting::AddPrefixToDynamicScriptId(
        id, UserScript::Source::kDynamicUserScript));
  });
}

base::ListValue WorldResults(
    const std::vector<api::user_scripts::WorldProperties>& worlds) {
  base::ListValue results =
      api::user_scripts::GetWorldConfigurations::Results::Create(worlds);
  for (base::Value& world : results[0].GetList()) {
    base::DictValue& values = world.GetDict();
    if (!values.contains("worldId")) {
      values.Set("worldId", "");
    }
    if (!values.contains("csp")) {
      values.Set("csp", base::Value());
    }
  }
  return results;
}

}  // namespace extensions::firefox_user_scripts_api
