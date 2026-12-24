// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/api/user_scripts/firefox_user_scripts_api.h"

#include <utility>
#include <vector>

#include "extensions/browser/api/scripting/firefox_scripting.h"
#include "extensions/common/api/scripting.h"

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

}  // namespace extensions::firefox_user_scripts_api
