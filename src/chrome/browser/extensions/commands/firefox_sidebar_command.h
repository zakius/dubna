// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_COMMANDS_FIREFOX_SIDEBAR_COMMAND_H_
#define CHROME_BROWSER_EXTENSIONS_COMMANDS_FIREFOX_SIDEBAR_COMMAND_H_

#include <string>

#include "extensions/common/extension_id.h"

namespace content {
class BrowserContext;
class WebContents;
}  // namespace content

namespace extensions {

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): Firefox's
// _execute_sidebar_action command, a shortcut or a menus item's command,
// toggles the sidebar of a Firefox add-on, without commands.onCommand or
// menus.onClicked. In another extension it is a command as any other.
bool IsFirefoxSidebarCommand(const Extension& extension,
                             const std::string& command);

// The same for the enabled extension `extension_id`.
bool IsFirefoxSidebarCommand(content::BrowserContext& context,
                             const ExtensionId& extension_id,
                             const std::string& command);

// Toggles the sidebar of `extension` in the window of the tab `web_contents`.
// Nothing happens without a tab, or where the window has no sidebar of the
// add-on: on Android, in a private window that it isn't allowed in, or without
// a sidebar_action.
void ToggleFirefoxSidebar(const Extension& extension,
                          content::WebContents* web_contents);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_COMMANDS_FIREFOX_SIDEBAR_COMMAND_H_
