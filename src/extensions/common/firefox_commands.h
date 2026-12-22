// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_COMMON_FIREFOX_COMMANDS_H_
#define EXTENSIONS_COMMON_FIREFOX_COMMANDS_H_

#include <string>
#include <string_view>

#include "base/values.h"

namespace extensions {

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): a Firefox add-on's
// commands as Firefox reads them.

// Sets `chromium_commands` to `commands`, the commands of a Firefox add-on's
// manifest, in the form Chromium's CommandsHandler reads. A command's
// suggested_key keeps the platforms that Firefox checks and uses (default,
// mac, linux and windows), and loses the others, android and ios among them,
// which Firefox ignores. In its keys, Command is Ctrl: both are Firefox's
// accel key, which is Command on macOS and Ctrl elsewhere. Returns false with
// Firefox's error in `error` for a key that Firefox refuses. Firefox takes a
// media key alone, F1 to F12 alone or with modifiers, and another key with
// one or two different modifiers other than Shift alone (Ctrl and Command
// are the same). F13 to F19 only the user may assign.
bool ReadFirefoxCommands(const base::DictValue& commands,
                         base::DictValue* chromium_commands,
                         std::u16string* error);

// Who sets a shortcut: an add-on's manifest, or the add-on or the user later,
// who may use F13 to F19 too.
enum class FirefoxShortcutSource { kManifest, kUpdate };

// Firefox's error for `shortcut`, as ShortcutUtils.validate() and
// Schemas.sys.mjs's manifestShortcutKey give it, or empty for a shortcut that
// Firefox takes.
std::string FirefoxShortcutError(std::string_view shortcut,
                                 FirefoxShortcutSource source);

// `shortcut`, which Firefox takes, as Chromium reads it: without spaces, and
// with Command as Ctrl.
std::string ChromiumShortcut(std::string_view shortcut);

// The description of the command `name` in `extension`'s manifest, or null.
const std::string* FirefoxManifestCommandDescription(const Extension& extension,
                                                     std::string_view name);

}  // namespace extensions

#endif  // EXTENSIONS_COMMON_FIREFOX_COMMANDS_H_
