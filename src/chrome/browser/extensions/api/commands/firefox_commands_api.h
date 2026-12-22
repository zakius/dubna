// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_COMMANDS_FIREFOX_COMMANDS_API_H_
#define CHROME_BROWSER_EXTENSIONS_API_COMMANDS_FIREFOX_COMMANDS_API_H_

#include "chrome/browser/extensions/api/commands/commands.h"
#include "content/public/browser/web_contents_observer.h"
#include "extensions/browser/extension_function.h"

// Firefox add-ons (dubna's webextensions/README.md): Firefox's commands
// functions that Chromium lacks (firefox_shortcuts.h).

// Outside the extensions namespace, as commands.h's CommandsGetAllFunction.
class CommandsUpdateFunction : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("commands.update", UNKNOWN)

 protected:
  ~CommandsUpdateFunction() override = default;
  ResponseAction Run() override;
};

class CommandsResetFunction : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("commands.reset", UNKNOWN)

 protected:
  ~CommandsResetFunction() override = default;
  ResponseAction Run() override;
};

// Shows chrome://extensions/shortcuts, where the user sets the shortcuts, in
// its tab or in a new one, and answers once the page has loaded.
class CommandsOpenShortcutSettingsFunction
    : public ExtensionFunction,
      public content::WebContentsObserver {
 public:
  DECLARE_EXTENSION_FUNCTION("commands.openShortcutSettings", UNKNOWN)

 protected:
  ~CommandsOpenShortcutSettingsFunction() override = default;
  ResponseAction Run() override;

  // content::WebContentsObserver:
  void DidStopLoading() override;
  void WebContentsDestroyed() override;

 private:
  void Finish();
};

#endif  // CHROME_BROWSER_EXTENSIONS_API_COMMANDS_FIREFOX_COMMANDS_API_H_
