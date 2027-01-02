// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/api/scripting/firefox_scripting.h"

#include <algorithm>
#include <deque>
#include <iterator>
#include <map>
#include <memory>
#include <utility>

#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/location.h"
#include "base/memory/scoped_refptr.h"
#include "base/no_destructor.h"
#include "base/one_shot_event.h"
#include "base/strings/escape.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/task/sequenced_task_runner.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "extensions/browser/extension_api_frame_id_map.h"
#include "extensions/browser/extension_function.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/browser/extension_system.h"
#include "extensions/browser/extension_user_script_loader.h"
#include "extensions/browser/extensions_browser_client.h"
#include "extensions/browser/user_script_manager.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_user_scripts.h"
#include "extensions/common/permissions/permissions_data.h"
#include "extensions/common/url_pattern.h"
#include "extensions/common/user_script.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace extensions::firefox_scripting {

namespace {

using api::scripting::RegisteredContentScript;

// `file` as Firefox finds it, from the page that calls.
GURL ResolveFile(const ExtensionFunction& function, const std::string& file) {
  // A call without a page takes files from the root.
  const GURL& page = function.source_url().is_valid()
                         ? function.source_url()
                         : function.extension()->url();
  return page.Resolve(file);
}

// The documentId `id` as the add-on gave it: the renderer turned Firefox's form
// into Chromium's (firefox_document_ids.h), 32 hex digits.
std::string DocumentIdForError(const std::string& id) {
  if (id.size() != 32) {
    return id;
  }
  std::string lower = base::ToLowerASCII(id);
  return base::JoinString(
      {lower.substr(0, 8), lower.substr(8, 4), lower.substr(12, 4),
       lower.substr(16, 4), lower.substr(20)},
      "-");
}

// Takes out of `ids` those of frames that the add-on may not script, unless
// that leaves none. `get_frame` gives an ID's frame, which exists.
template <typename Id, typename GetFrame>
void KeepAccessibleFrames(const Extension& extension,
                          int tab_id,
                          std::vector<Id>& ids,
                          GetFrame get_frame) {
  std::vector<Id> accessible;
  for (const Id& id : ids) {
    std::string error;
    if (scripting::HasPermissionToInjectIntoFrame(
            *extension.permissions_data(), tab_id, get_frame(id), &error)) {
      accessible.push_back(id);
    }
  }
  if (!accessible.empty()) {
    ids = std::move(accessible);
  }
}

std::optional<std::string> CheckScriptId(const std::string& id) {
  if (id.empty() || id.starts_with(UserScript::kReservedScriptIDPrefix)) {
    return "Invalid content script id.";
  }
  return std::nullopt;
}

std::string NoSuchScriptError(const std::string& id) {
  return base::StrCat({"Content script with id \"", id, "\" does not exist."});
}

std::optional<std::string> CheckMatchPatterns(
    const std::vector<std::string>& patterns) {
  for (const std::string& pattern : patterns) {
    if (IsFirefoxExtensionPattern(pattern)) {
      continue;
    }
    if (URLPattern(UserScript::ValidUserScriptSchemes()).Parse(pattern) !=
        URLPattern::ParseResult::kSuccess) {
      return base::StrCat({"Invalid url pattern: ", pattern});
    }
  }
  return std::nullopt;
}

// `existing` is the script that `script` updates, or null.
std::optional<std::string> CheckScriptParams(
    const RegisteredContentScript& script,
    const UserScript* existing) {
  const bool has_js = script.js ? !script.js->empty()
                                : existing && !existing->js_scripts().empty();
  const bool has_css = script.css
                           ? !script.css->empty()
                           : existing && !existing->css_scripts().empty();
  if (!has_js && !has_css) {
    return "At least one js or css must be specified.";
  }
  if (script.matches ? script.matches->empty() : !existing) {
    return "matches must be specified.";
  }
  if (script.matches) {
    if (auto error = CheckMatchPatterns(*script.matches)) {
      return error;
    }
  }
  if (script.exclude_matches) {
    return CheckMatchPatterns(*script.exclude_matches);
  }
  return std::nullopt;
}

std::set<std::string> RegisteredIds(const ExtensionUserScriptLoader& loader) {
  return loader.GetDynamicScriptIDs(UserScript::Source::kDynamicContentScript);
}

std::string PrefixedId(const std::string& id) {
  return scripting::AddPrefixToDynamicScriptId(
      id, UserScript::Source::kDynamicContentScript);
}

// The calls of one add-on that wait for their turn, in order. The first is the
// one that runs, and null: it must be able to end.
using Line = std::deque<scoped_refptr<ExtensionFunction>>;

std::map<std::string, Line>& Lines() {
  static base::NoDestructor<std::map<std::string, Line>> lines;
  return *lines;
}

// Runs a call whose turn has come, unless its add-on or profile went away.
void RunAgain(scoped_refptr<ExtensionFunction> function) {
  if (function->browser_context() &&
      ExtensionRegistry::Get(function->browser_context())
          ->enabled_extensions()
          .Contains(function->extension_id())) {
    function->Run().Execute();
  }
}

}  // namespace

std::optional<std::string> CheckInjection(
    const ExtensionFunction& function,
    std::string_view code_name,
    bool has_code,
    std::optional<std::vector<std::string>>& files,
    api::scripting::InjectionTarget& target) {
  const Extension& extension = *function.extension();
  content::WebContents* tab = nullptr;
  if (!ExtensionsBrowserClient::Get()->IsValidTabId(
          function.browser_context(), target.tab_id,
          function.include_incognito_information(), &tab)) {
    return base::StrCat(
        {"Invalid tab ID: ", base::NumberToString(target.tab_id)});
  }
  if (files.has_value() == has_code) {
    return base::StrCat(
        {"Exactly one of files and ", code_name, " must be specified."});
  }
  if (files) {
    for (std::string& file : *files) {
      GURL url = ResolveFile(function, file);
      if (!url.is_valid() ||
          !url::Origin::Create(url).IsSameOriginWith(extension.origin())) {
        return "Files to be injected must be within the extension";
      }
      // The path without its leading "/".
      file = base::UnescapeBinaryURLComponent(url.path().substr(1));
    }
  }
  if (target.document_ids && target.frame_ids) {
    return "Cannot specify both 'documentIds' and 'frameIds'.";
  }
  const bool all_frames = target.all_frames.value_or(false);
  if (all_frames && target.frame_ids) {
    return "Cannot specify both 'allFrames' and 'frameIds'.";
  }
  if (all_frames && target.document_ids) {
    return "Cannot specify both 'allFrames' and 'documentIds'.";
  }

  if (target.document_ids) {
    auto get_frame = [](const std::string& id) -> content::RenderFrameHost* {
      ExtensionApiFrameIdMap::DocumentId document_id =
          ExtensionApiFrameIdMap::DocumentIdFromString(id);
      return document_id ? ExtensionApiFrameIdMap::Get()
                               ->GetRenderFrameHostByDocumentId(document_id)
                         : nullptr;
    };
    for (const std::string& id : *target.document_ids) {
      content::RenderFrameHost* frame = get_frame(id);
      if (!frame || content::WebContents::FromRenderFrameHost(frame) != tab) {
        return base::StrCat({"Invalid documentId: ", DocumentIdForError(id)});
      }
    }
    KeepAccessibleFrames(extension, target.tab_id, *target.document_ids,
                         get_frame);
  }
  if (target.frame_ids) {
    auto get_frame = [tab](int id) {
      return ExtensionApiFrameIdMap::GetRenderFrameHostById(tab, id);
    };
    std::vector<std::string> invalid;
    for (int id : *target.frame_ids) {
      std::string text = base::NumberToString(id);
      if (!get_frame(id) && !std::ranges::contains(invalid, text)) {
        invalid.push_back(std::move(text));
      }
    }
    if (!invalid.empty()) {
      return base::StrCat(
          {"Invalid frame IDs: [", base::JoinString(invalid, ", "), "]."});
    }
    KeepAccessibleFrames(extension, target.tab_id, *target.frame_ids,
                         get_frame);
  }
  return std::nullopt;
}

bool HasNoFrames(const api::scripting::InjectionTarget& target) {
  return (target.frame_ids && target.frame_ids->empty()) ||
         (target.document_ids && target.document_ids->empty());
}

base::expected<std::vector<api::scripting::InjectionResult>, std::string>
InjectionResults(const ExtensionFunction& function,
                 const base::ListValue& args,
                 std::vector<ScriptExecutor::FrameResult> frame_results) {
  std::vector<api::scripting::InjectionResult> results;
  std::string first_error;
  for (ScriptExecutor::FrameResult& frame_result : frame_results) {
    if (!frame_result.error.empty()) {
      if (first_error.empty()) {
        first_error = std::move(frame_result.error);
      }
      continue;
    }
    api::scripting::InjectionResult result;
    result.frame_id = frame_result.frame_id;
    if (frame_result.document_id) {
      result.document_id = frame_result.document_id.ToString();
    }
    // Not a dictionary when the frame went away before its scripts ended.
    if (base::DictValue* outcome = frame_result.value.GetIfDict()) {
      if (base::DictValue* error = outcome->FindDict("error")) {
        if (error->empty()) {
          std::string path = "<anonymous code>";
          // `files` of scripting.executeScript(), `js` of
          // userScripts.execute().
          const base::ListValue* files = args[0].GetDict().FindList("files");
          const base::ListValue* sources = args[0].GetDict().FindList("js");
          const std::string* file = nullptr;
          if (files && !files->empty()) {
            file = files->back().GetIfString();
          } else if (sources && !sources->empty()) {
            file = sources->back().GetDict().FindString("file");
          }
          if (file) {
            path = ResolveFile(function, *file).spec();
          }
          return base::unexpected(base::StrCat(
              {"Script '", path, "' result is non-structured-clonable data"}));
        }
        result.error = base::Value(std::move(*error));
      } else {
        result.result = outcome->Extract("result");
      }
    }
    results.push_back(std::move(result));
  }
  if (results.empty() && !first_error.empty()) {
    return base::unexpected(std::move(first_error));
  }

  const base::ListValue* document_ids =
      args[0].GetDict().FindListByDottedPath("target.documentIds");
  // A smaller place is earlier. Without `documentIds`, the frames are in the
  // order they came to the page, the top frame, whose ID is 0, first.
  auto place = [document_ids](const api::scripting::InjectionResult& result) {
    if (!document_ids) {
      return result.frame_id;
    }
    auto it =
        std::ranges::find_if(*document_ids, [&result](const base::Value& id) {
          return result.document_id == id.GetString();
        });
    return static_cast<int>(it - document_ids->begin());
  };
  std::ranges::stable_sort(results, {}, place);
  return results;
}

Turn::Turn() = default;

Turn::~Turn() {
  End();
}

void Turn::End() {
  if (line_.empty()) {
    return;
  }
  auto it = Lines().find(std::exchange(line_, std::string()));
  it->second.pop_front();
  if (it->second.empty()) {
    Lines().erase(it);
    return;
  }
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(&RunAgain, std::move(it->second.front())));
}

bool Turn::HasCome(ExtensionFunction& function) {
  if (!line_.empty()) {
    return true;
  }
  line_ = base::StrCat({function.browser_context()->UniqueId(), " ",
                        function.extension()->id()});
  Line& line = Lines()[line_];
  if (line.empty()) {
    line.push_back(nullptr);
    const base::OneShotEvent* loaded =
        ExtensionSystem::Get(function.browser_context())
            ->user_script_manager()
            ->GetUserScriptLoaderForExtension(function.extension()->id())
            ->firefox_initial_scripts_loaded();
    if (!loaded || loaded->is_signaled()) {
      return true;
    }
    loaded->Post(FROM_HERE,
                 base::BindOnce(&RunAgain, base::WrapRefCounted(&function)));
    return false;
  }
  line.push_back(&function);
  return false;
}

scripting::ValidateScriptsResult ValidateScriptsOnFileThread(
    ExtensionResource::SymlinkPolicy symlink_policy,
    UserScriptList scripts) {
  auto lacks_file = [symlink_policy](const UserScript::ContentList& contents) {
    return std::ranges::any_of(contents, [symlink_policy](const auto& content) {
      return content->source() == UserScript::Content::Source::kFile &&
             !base::PathExists(ExtensionResource::GetFilePath(
                 content->extension_root(), content->relative_path(),
                 symlink_policy));
    });
  };
  UserScriptList complete;
  UserScriptList incomplete;
  std::map<std::string, size_t> order;
  for (std::unique_ptr<UserScript>& script : scripts) {
    order.emplace(script->id(), order.size());
    bool lacks =
        lacks_file(script->js_scripts()) || lacks_file(script->css_scripts());
    (lacks ? incomplete : complete).push_back(std::move(script));
  }
  scripting::ValidateScriptsResult result =
      scripting::ValidateParsedScriptsOnFileThread(symlink_policy,
                                                   std::move(complete));
  // Also after an error, when the caller forgets the IDs of them all.
  std::ranges::move(incomplete, std::back_inserter(result.first));
  std::ranges::sort(result.first, {}, [&order](const auto& script) {
    return order[script->id()];
  });
  return result;
}

std::optional<std::string> CheckContentScripts(
    const std::vector<RegisteredContentScript>& scripts,
    const ExtensionUserScriptLoader& loader,
    bool is_update) {
  const std::set<std::string> registered = RegisteredIds(loader);
  std::set<std::string> seen;
  for (const RegisteredContentScript& script : scripts) {
    if (auto error = CheckScriptId(script.id)) {
      return error;
    }
    const std::string prefixed_id = PrefixedId(script.id);
    const bool exists = registered.contains(prefixed_id);
    if (is_update && !exists) {
      return NoSuchScriptError(script.id);
    }
    if (!is_update && exists) {
      return base::StrCat({"Content script with id \"", script.id,
                           "\" is already registered."});
    }
    if (!seen.insert(script.id).second) {
      return base::StrCat({"Script ID \"", script.id,
                           "\" found more than once in 'scripts' array."});
    }

    const UserScript* existing = nullptr;
    if (is_update) {
      const UserScriptList& loaded = loader.GetLoadedDynamicScripts();
      auto it = std::ranges::find(loaded, prefixed_id, &UserScript::id);
      // Still loading: Chromium's own check refuses the update.
      if (it == loaded.end()) {
        continue;
      }
      existing = it->get();
    }
    if (auto error = CheckScriptParams(script, existing)) {
      return error;
    }
    if (script.css_origin &&
        !base::EqualsCaseInsensitiveASCII(*script.css_origin, "author") &&
        !base::EqualsCaseInsensitiveASCII(*script.css_origin, "user")) {
      return base::StrCat(
          {"Error processing cssOrigin: Invalid enumeration value \"",
           base::ToLowerASCII(*script.css_origin), "\""});
    }
  }
  return std::nullopt;
}

std::optional<std::string> CheckUnregisteredIds(
    const std::vector<std::string>& ids,
    const ExtensionUserScriptLoader& loader) {
  const std::set<std::string> registered = RegisteredIds(loader);
  for (const std::string& id : ids) {
    if (auto error = CheckScriptId(id)) {
      return error;
    }
    if (!registered.contains(PrefixedId(id))) {
      return NoSuchScriptError(id);
    }
  }
  return std::nullopt;
}

std::set<std::string> StillPersistentIds(
    const std::vector<RegisteredContentScript>& scripts,
    const ExtensionUserScriptLoader& loader) {
  const std::set<std::string> persistent =
      loader.GetPersistentDynamicScriptIDs();
  std::set<std::string> still_persistent;
  for (const RegisteredContentScript& script : scripts) {
    if (!script.persist_across_sessions && persistent.contains(script.id)) {
      still_persistent.insert(script.id);
    }
  }
  return still_persistent;
}

api::extension_types::CSSOrigin ParseCssOrigin(
    const std::optional<std::string>& css_origin) {
  return css_origin && base::EqualsCaseInsensitiveASCII(*css_origin, "user")
             ? api::extension_types::CSSOrigin::kUser
             : api::extension_types::CSSOrigin::kNone;
}

std::string CssOriginName(api::extension_types::CSSOrigin css_origin) {
  return css_origin == api::extension_types::CSSOrigin::kUser ? "user"
                                                              : "author";
}

}  // namespace extensions::firefox_scripting
