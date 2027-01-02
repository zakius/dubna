// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_API_USER_SCRIPTS_FIREFOX_USER_SCRIPTS_API_H_
#define EXTENSIONS_BROWSER_API_USER_SCRIPTS_FIREFOX_USER_SCRIPTS_API_H_

#include <optional>
#include <string>
#include <vector>

#include "base/values.h"
#include "extensions/common/api/user_scripts.h"

class ExtensionFunction;

namespace extensions {
class ExtensionUserScriptLoader;
}  // namespace extensions

// Firefox add-ons (dubna's webextensions/README.md): what Firefox's userScripts
// API of Manifest V3 does and Chromium's doesn't, for the add-ons that
// IsFirefoxAddOn() names. user_scripts_api.cc calls these functions. The API of
// Manifest V2 is another one (firefox_user_scripts.h).
namespace extensions::firefox_user_scripts_api {

// firefox_scripting::CheckInjection() for the `target` of a call of execute(),
// which Firefox checks as it checks scripting.executeScript()'s.
std::optional<std::string> CheckTarget(
    const ExtensionFunction& function,
    api::user_scripts::InjectionTarget& target);

// Whether CheckTarget() found that `target` names no frame at all.
bool HasNoFrames(const api::user_scripts::InjectionTarget& target);

// The error that Firefox gives for the IDs and the world IDs of `scripts`, the
// argument of register(), or of update() if `is_update`. `loader` has the
// scripts that are registered.
std::optional<std::string> CheckScripts(
    const ExtensionUserScriptLoader& loader,
    const std::vector<api::user_scripts::RegisteredUserScript>& scripts,
    bool is_update);

// The error that Firefox gives for `ids`, those of a script filter.
std::optional<std::string> CheckIds(const std::vector<std::string>& ids);

// IsValidWorldId() of user_scripts_api.cc, with Firefox's limit, which counts
// UTF-16 units, and its errors. An empty `world_id` is the default world, also
// for a script of the page's world.
bool IsValidWorldId(api::user_scripts::ExecutionWorld world,
                    std::optional<std::string>& world_id,
                    std::string* error);

// Changes `script`, an argument of register() or what update() makes of a
// script, to what Chromium takes: a script with `includeGlobs` needs no
// `matches`. Returns Firefox's error for a script with neither.
std::optional<std::string> PrepareScript(
    api::user_scripts::RegisteredUserScript& script);

// getScripts()'s results for `scripts`, with the values that Firefox gives
// where a script has none: null, and an empty `js` and `worldId`. An add-on may
// compare them with what it would register.
base::ListValue ScriptResults(
    const std::vector<api::user_scripts::RegisteredUserScript>& scripts);

// Removes those of `ids`, the IDs of a call of unregister(), that no script in
// `loader` has.
void RemoveUnknownIds(const ExtensionUserScriptLoader& loader,
                      std::vector<std::string>& ids);

// getWorldConfigurations()'s results for `worlds`, with an empty `worldId` for
// the default world and a null `csp` for a world without one, as in Firefox.
base::ListValue WorldResults(
    const std::vector<api::user_scripts::WorldProperties>& worlds);

}  // namespace extensions::firefox_user_scripts_api

#endif  // EXTENSIONS_BROWSER_API_USER_SCRIPTS_FIREFOX_USER_SCRIPTS_API_H_
