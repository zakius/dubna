// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_COMMON_FIREFOX_USER_SCRIPTS_H_
#define EXTENSIONS_COMMON_FIREFOX_USER_SCRIPTS_H_

#include <optional>
#include <string>
#include <string_view>

class GURL;

namespace extensions {

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): Firefox's Manifest V2
// user_scripts key and its userScripts.register(). Chromium's userScripts is
// Firefox's Manifest V3 API, with another register(), so this one's schema is
// userScriptsLegacy, and the bindings show it to an add-on as userScripts.
//
// A registered user script is a dynamic content script, as
// contentScripts.register() makes, in a user script world of its own. Its
// JavaScript sources are, in this order, the scriptMetadata as JSON, the
// add-on's api_script if it has one, and the script's own, which
// extensions/renderer/firefox_user_scripts.h takes apart.

inline constexpr std::string_view kFirefoxUserScriptsApi = "userScriptsLegacy";

// The world of the user script whose dynamic script ID is `script_id`. No
// other API takes a world ID that starts with "_".
std::string FirefoxUserScriptWorld(std::string_view script_id);
bool IsFirefoxUserScriptWorld(const std::optional<std::string>& world_id);

// The URL of the add-on's api_script, or an empty one without it.
GURL FirefoxUserScriptsApiScript(const Extension& extension);

// Firefox scripting accepts these patterns but cannot inject into an
// extension document. Validate the host and path without granting a scheme.
bool IsFirefoxExtensionPattern(std::string_view pattern);

}  // namespace extensions

#endif  // EXTENSIONS_COMMON_FIREFOX_USER_SCRIPTS_H_
