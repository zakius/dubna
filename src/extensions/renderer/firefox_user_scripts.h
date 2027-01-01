// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_FIREFOX_USER_SCRIPTS_H_
#define EXTENSIONS_RENDERER_FIREFOX_USER_SCRIPTS_H_

#include <cstdint>
#include <string_view>
#include <vector>

#include "extensions/common/extension_id.h"
#include "third_party/blink/public/web/web_script_source.h"

namespace blink {
class WebLocalFrame;
}

namespace extensions {

class ScriptContext;
class UserScript;

// Firefox add-ons (dubna's webextensions/README.md): Firefox's Manifest V2 user
// scripts in a page (extensions/common/firefox_user_scripts.h). Before a
// document's first user script, the add-on's api_script runs in its content
// scripts' world. Before each user script, the api_script's onBeforeScript
// listeners get an object that adds globals to the script
// (firefox_user_script_membrane.h). The script then runs in its own world,
// which has no extension API.

// Does what comes before a user script of `extension_id` runs in the world
// `user_world` of `frame`, and leaves only the script's own code in `sources`.
// `api_world` is the world of the add-on's content scripts. Returns false if
// the add-on's code removed the frame.
bool PrepareFirefoxUserScript(blink::WebLocalFrame* frame,
                              const ExtensionId& extension_id,
                              int32_t api_world,
                              int32_t user_world,
                              std::vector<blink::WebScriptSource>& sources);

// Gives `script_context` a V8 security token of its own, if it is a user
// script's world, or the content scripts' of a Manifest V2 add-on that may have
// user scripts. Blink gives one add-on's worlds in frames of one origin the same
// token, and V8 then shows a script the other world's functions on the call
// stack (Function.prototype.caller, Error.prepareStackTrace), with which it
// gets that world's globals. Blink still checks access to other frames by their
// origin and world.
void SeparateFirefoxUserScripts(ScriptContext* script_context);

// Adds userScripts.onBeforeScript to the content scripts of an add-on with an
// api_script. As in Firefox, their userScripts has nothing else.
void AddFirefoxUserScriptsEvent(ScriptContext* script_context);

// Whether `script_context` is the world of a Manifest V2 user script.
bool IsFirefoxUserScriptContext(const ScriptContext& script_context);

// Whether `script_context` is a user script's world that gets neither browser
// nor chrome: each one of Manifest V2, and in Manifest V3 one whose messaging
// userScripts.configureWorld() didn't turn on.
bool IsFirefoxUserScriptWithoutApi(ScriptContext& script_context);

// Whether `script` is one that a Firefox add-on registered with Manifest V3's
// userScripts.register() before it lost the userScripts permission. As in
// Firefox, it stays registered and doesn't run without the permission.
bool LostFirefoxUserScriptsPermission(const UserScript& script);

// The name that an add-on sees the API `api_name` by.
std::string_view FirefoxApiProperty(std::string_view api_name);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_FIREFOX_USER_SCRIPTS_H_
