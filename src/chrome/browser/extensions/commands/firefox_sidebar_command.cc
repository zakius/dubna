// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/commands/firefox_sidebar_command.h"

#include "chrome/browser/extensions/browser_window_util.h"
#include "chrome/browser/ui/extensions/extension_side_panel_utils.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/common/extension.h"
#include "extensions/common/extension_set.h"
#include "extensions/common/firefox_add_on.h"

namespace extensions {

bool IsFirefoxSidebarCommand(const Extension& extension,
                             const std::string& command) {
  return command == "_execute_sidebar_action" && IsFirefoxAddOn(extension);
}

bool IsFirefoxSidebarCommand(content::BrowserContext& context,
                             const ExtensionId& extension_id,
                             const std::string& command) {
  const Extension* const extension =
      ExtensionRegistry::Get(&context)->enabled_extensions().GetByID(
          extension_id);
  return extension && IsFirefoxSidebarCommand(*extension, command);
}

void ToggleFirefoxSidebar(const Extension& extension,
                          content::WebContents* web_contents) {
  if (web_contents) {
    side_panel_util::ToggleExtensionSidePanel(
        browser_window_util::GetBrowserForTabContents(*web_contents),
        extension.id());
  }
}

}  // namespace extensions
