// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_COMMANDS_FIREFOX_SHORTCUTS_H_
#define CHROME_BROWSER_EXTENSIONS_COMMANDS_FIREFOX_SHORTCUTS_H_

#include <string>
#include <string_view>

#include "base/values.h"

namespace content {
class BrowserContext;
}

namespace extensions {

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): commands.update() and
// commands.reset() of a Firefox add-on, on Chromium's CommandService. What an
// add-on sets is kept over a restart and an update of the add-on, as what the
// user sets on the shortcuts page is, and goes when the add-on is
// uninstalled.
//
// Two of Firefox's add-ons may have the same shortcut, and the first one gets
// the key. Here a shortcut has one owner, so an add-on can't take one that
// another extension has, or one of the browser's that no add-on may take
// (firefox_reserved_shortcuts.h): its command then has no shortcut, as one
// whose suggested key is taken at install. A key that another of the add-on's
// commands has moves to the new one, and only that one's change is told.

// Whether `extension`'s manifest has the command `name`.
bool HasFirefoxCommand(const Extension& extension, std::string_view name);

// The shortcut that `extension`'s command `name` has, in the form a manifest
// and commands.update() take ("Ctrl+Shift+Period"), or empty.
std::string FirefoxCommandShortcut(content::BrowserContext* context,
                                   const Extension& extension,
                                   const std::string& name);

// Gives the command `name` `shortcut`, which FirefoxShortcutError() accepts,
// or no shortcut when it is empty.
void SetFirefoxCommandShortcut(content::BrowserContext* context,
                               const Extension& extension,
                               const std::string& name,
                               std::string_view shortcut);

// Gives the command `name` `description`, which only commands.getAll()
// returns.
void SetFirefoxCommandDescription(content::BrowserContext* context,
                                  const Extension& extension,
                                  const std::string& name,
                                  const std::string& description);

// Gives the command `name` its manifest's shortcut and description again.
void ResetFirefoxCommand(content::BrowserContext* context,
                         const Extension& extension,
                         const std::string& name);

// Sets the description and the shortcut of each command in `commands`, the
// result of commands.getAll(), as Firefox has them: null for a command
// without a description, and the shortcut in the form that commands.update()
// takes. Takes out the one that Chromium adds for the toolbar button of an
// add-on whose manifest doesn't name it.
void SetFirefoxCommandDetails(content::BrowserContext* context,
                              const Extension& extension,
                              base::ListValue& commands);

// Fires commands.onChanged in `extension`, a Firefox add-on, if the shortcut
// of its command `name` isn't `old_shortcut` any more.
void DispatchFirefoxShortcutChange(content::BrowserContext* context,
                                   const Extension& extension,
                                   const std::string& name,
                                   const std::string& old_shortcut);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_COMMANDS_FIREFOX_SHORTCUTS_H_
