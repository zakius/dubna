// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_API_SCRIPTING_FIREFOX_SCRIPTING_H_
#define EXTENSIONS_BROWSER_API_SCRIPTING_FIREFOX_SCRIPTING_H_

#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "base/types/expected.h"
#include "base/values.h"
#include "extensions/browser/script_executor.h"
#include "extensions/browser/scripting_utils.h"
#include "extensions/common/api/extension_types.h"
#include "extensions/common/api/scripting.h"
#include "extensions/common/extension_resource.h"
#include "extensions/common/user_script.h"

class ExtensionFunction;

// Firefox add-ons (dubna's webextensions/README.md): what Firefox's scripting
// API does and Chromium's doesn't, for the add-ons that IsFirefoxAddOn() names.
// scripting_api.cc asks these functions first, and then does what it does for
// every extension.
namespace extensions {

class ExtensionUserScriptLoader;

namespace firefox_scripting {

// Firefox's checks of a call of executeScript(), insertCSS() or removeCSS(), in
// its order. Returns the error, or nullopt if Firefox takes the call, and then
// changes it to what Chromium takes:
//
// - `files` are relative to the page that calls, not to the add-on's root.
// - `target` loses the frames that the add-on may not script, unless it may
//   script none of them. Chromium refuses the whole call for one such frame,
//   and Firefox leaves the frame out. Chromium's own check of each frame still
//   follows.
//
// `code_name` is the member that takes the place of `files` ("func"), and
// `has_code` whether the call has it. A `target` without a frame ID left is a
// call for no frame, which does nothing.
std::optional<std::string> CheckInjection(
    const ExtensionFunction& function,
    std::string_view code_name,
    bool has_code,
    std::optional<std::vector<std::string>>& files,
    api::scripting::InjectionTarget& target);

// Whether CheckInjection() found that `target` names no frame at all.
bool HasNoFrames(const api::scripting::InjectionTarget& target);

// executeScript()'s results from `frame_results`, whose values are what
// blink's RunFirefoxInjection() (core/frame/firefox_content_script.h) made:
// each frame gives its script's `result` or its `error`. The error stays in the
// form it came in, {clone: "<base64>"} or a DOMException's {name, message},
// which the add-on's bindings turn into the value
// (firefox_scripting_results.h). As in Firefox, the call fails when no frame
// ran the scripts, and when an error can't be cloned. The results are in the
// order of the call's `documentIds`, or else of the frame IDs.
//
// `args` are the function's arguments and `function` the call.
base::expected<std::vector<api::scripting::InjectionResult>, std::string>
InjectionResults(const ExtensionFunction& function,
                 const base::ListValue& args,
                 std::vector<ScriptExecutor::FrameResult> frame_results);

// An add-on's place in the line of its calls that read or change its registered
// scripts. Firefox runs those one after the other, so an add-on may register a
// script and list or update it without waiting. Chromium reads the script's
// files first, and meanwhile starts the next call. The first call also waits
// until the browser has read what the add-on registered in earlier sessions:
// Firefox does that before the add-on starts.
class Turn {
 public:
  Turn();
  Turn(const Turn&) = delete;
  Turn& operator=(const Turn&) = delete;
  // Lets the next call run.
  ~Turn();

  // Whether `function`, which owns this and calls this first in its Run(), may
  // go on. If not, Run() runs again when the calls before it have ended.
  bool HasCome(ExtensionFunction& function);

  // Lets the next call run before `function` has answered.
  void End();

 private:
  // The add-on's line, or empty before HasCome() and after End().
  std::string line_;
};

// Checks the files of `scripts` as ValidateParsedScriptsOnFileThread() does,
// but takes a script with a file that the add-on doesn't have. Firefox looks
// for the files only when the script runs.
scripting::ValidateScriptsResult ValidateScriptsOnFileThread(
    ExtensionResource::SymlinkPolicy symlink_policy,
    UserScriptList scripts);

// Firefox's checks of registerContentScripts() and, if `is_update`,
// updateContentScripts(). Returns the error, or nullopt if Firefox takes
// `scripts`.
std::optional<std::string> CheckContentScripts(
    const std::vector<api::scripting::RegisteredContentScript>& scripts,
    const ExtensionUserScriptLoader& loader,
    bool is_update);

// The error of unregisterContentScripts() for `ids`, or nullopt.
std::optional<std::string> CheckUnregisteredIds(
    const std::vector<std::string>& ids,
    const ExtensionUserScriptLoader& loader);

// Those of `scripts`, the arguments of updateContentScripts() with their IDs
// prefixed, that persist across sessions and that the update leaves so by not
// saying. Chromium's update forgets them.
std::set<std::string> StillPersistentIds(
    const std::vector<api::scripting::RegisteredContentScript>& scripts,
    const ExtensionUserScriptLoader& loader);

// A script's `cssOrigin`, which only a Firefox add-on's bindings take, and
// back.
api::extension_types::CSSOrigin ParseCssOrigin(
    const std::optional<std::string>& css_origin);
std::string CssOriginName(api::extension_types::CSSOrigin css_origin);

}  // namespace firefox_scripting
}  // namespace extensions

#endif  // EXTENSIONS_BROWSER_API_SCRIPTING_FIREFOX_SCRIPTING_H_
