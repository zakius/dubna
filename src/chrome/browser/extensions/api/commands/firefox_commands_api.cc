// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/commands/firefox_commands_api.h"

#include <string>

#include "base/strings/strcat.h"
#include "base/values.h"
#include "build/build_config.h"
#include "chrome/browser/extensions/commands/firefox_shortcuts.h"
#include "chrome/browser/profiles/profile.h"
#include "extensions/common/firefox_commands.h"

#if !BUILDFLAG(IS_ANDROID)
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/navigator/browser_navigator.h"
#include "chrome/browser/ui/navigator/browser_navigator_params.h"
#include "chrome/browser/ui/scoped_tabbed_browser_displayer.h"
#include "chrome/browser/ui/singleton_tabs.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/common/webui_url_constants.h"
#include "content/public/browser/web_contents.h"
#include "url/gurl.h"
#endif

namespace {

std::string UnknownCommand(const std::string& name) {
  return base::StrCat({"Unknown command \"", name, "\""});
}

}  // namespace

// Chromium's commands.json is among the schemas that the schema compiler makes
// no C++ types of, so these read their arguments themselves.
ExtensionFunction::ResponseAction CommandsUpdateFunction::Run() {
  EXTENSION_FUNCTION_VALIDATE(!args().empty() && args()[0].is_dict());
  const base::DictValue& detail = args()[0].GetDict();
  const std::string* name = detail.FindString("name");
  const std::string* description = detail.FindString("description");
  const std::string* shortcut = detail.FindString("shortcut");
  EXTENSION_FUNCTION_VALIDATE(name);
  // The bindings refuse such a shortcut (firefox_command_shortcuts.h).
  EXTENSION_FUNCTION_VALIDATE(
      !shortcut || shortcut->empty() ||
      extensions::FirefoxShortcutError(
          *shortcut, extensions::FirefoxShortcutSource::kUpdate)
          .empty());

  if (!extensions::HasFirefoxCommand(*extension(), *name)) {
    return RespondNow(Error(UnknownCommand(*name)));
  }
  // Firefox ignores an empty description.
  if (description && !description->empty()) {
    extensions::SetFirefoxCommandDescription(browser_context(), *extension(),
                                             *name, *description);
  }
  if (shortcut) {
    std::string old_shortcut = extensions::FirefoxCommandShortcut(
        browser_context(), *extension(), *name);
    extensions::SetFirefoxCommandShortcut(browser_context(), *extension(),
                                          *name, *shortcut);
    extensions::DispatchFirefoxShortcutChange(browser_context(), *extension(),
                                              *name, old_shortcut);
  }
  return RespondNow(NoArguments());
}

ExtensionFunction::ResponseAction CommandsResetFunction::Run() {
  EXTENSION_FUNCTION_VALIDATE(!args().empty() && args()[0].is_string());
  const std::string& name = args()[0].GetString();
  if (!extensions::HasFirefoxCommand(*extension(), name)) {
    return RespondNow(Error(UnknownCommand(name)));
  }
  // Firefox fires no onChanged here.
  extensions::ResetFirefoxCommand(browser_context(), *extension(), name);
  return RespondNow(NoArguments());
}

ExtensionFunction::ResponseAction CommandsOpenShortcutSettingsFunction::Run() {
#if BUILDFLAG(IS_ANDROID)
  return RespondNow(Error("No browser window available"));
#else
  // Private windows don't show chrome://extensions.
  chrome::ScopedTabbedBrowserDisplayer displayer(
      Profile::FromBrowserContext(browser_context())->GetOriginalProfile());
  BrowserWindowInterface* browser = displayer.browser_window_interface();
  if (!browser) {
    return RespondNow(Error("No browser window available"));
  }
  // The page's own address for its shortcuts, which finds a tab that has them
  // open. The page changes kExtensionConfigureCommandsSubPage to it.
  NavigateParams params = GetSingletonTabNavigateParams(
      browser, GURL(chrome::kChromeUIExtensionsURL).Resolve("shortcuts"));
  Navigate(&params);
  content::WebContents* contents =
      browser->GetTabStripModel()->GetActiveWebContents();
  if (!contents || !contents->IsLoading()) {
    return RespondNow(NoArguments());
  }
  Observe(contents);
  AddRef();  // Balanced in Finish().
  return RespondLater();
#endif
}

void CommandsOpenShortcutSettingsFunction::DidStopLoading() {
  Finish();
}

void CommandsOpenShortcutSettingsFunction::WebContentsDestroyed() {
  Finish();
}

void CommandsOpenShortcutSettingsFunction::Finish() {
  Observe(nullptr);
  Respond(NoArguments());
  Release();  // Balanced in Run().
}
