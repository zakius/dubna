// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_API_USER_SCRIPTS_FIREFOX_USER_SCRIPTS_API_H_
#define EXTENSIONS_BROWSER_API_USER_SCRIPTS_FIREFOX_USER_SCRIPTS_API_H_

#include <optional>
#include <string>

#include "extensions/common/api/user_scripts.h"

class ExtensionFunction;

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

}  // namespace extensions::firefox_user_scripts_api

#endif  // EXTENSIONS_BROWSER_API_USER_SCRIPTS_FIREFOX_USER_SCRIPTS_API_H_
