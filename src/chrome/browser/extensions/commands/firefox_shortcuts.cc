// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/commands/firefox_shortcuts.h"

#include <memory>
#include <utility>
#include <vector>

#include "chrome/browser/extensions/commands/command_service.h"
#include "chrome/browser/extensions/commands/firefox_reserved_shortcuts.h"
#include "extensions/browser/event_router.h"
#include "extensions/browser/extension_event_histogram_value.h"
#include "extensions/browser/extension_prefs.h"
#include "extensions/common/api/commands/commands_handler.h"
#include "extensions/common/command.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/firefox_commands.h"
#include "extensions/common/manifest.h"
#include "extensions/common/manifest_constants.h"
#include "ui/base/accelerators/accelerator.h"
#include "ui/base/accelerators/command.h"
#include "ui/events/keycodes/keyboard_codes.h"

namespace extensions {

namespace {

// The descriptions that commands.update() set, by command name.
constexpr char kFirefoxCommandDescriptionsPref[] =
    "firefox_command_descriptions";

bool IsUnset(const ui::Accelerator& accelerator) {
  return accelerator.key_code() == ui::VKEY_UNKNOWN;
}

// The names of `extension`'s commands.
std::vector<std::string> CommandNames(const Extension& extension) {
  std::vector<std::string> names;
  const base::DictValue* commands =
      extension.manifest()->available_values().FindDict(
          manifest_keys::kCommands);
  if (commands) {
    for (const auto item : *commands) {
      names.push_back(item.first);
    }
  }
  return names;
}

// The shortcut that the manifest suggests for the command `name` on this
// platform.
ui::Accelerator SuggestedShortcut(const Extension& extension,
                                  const std::string& name) {
  if (const ui::CommandMap* named = CommandsInfo::GetNamedCommands(&extension)) {
    if (auto it = named->find(name); it != named->end()) {
      return it->second.accelerator();
    }
  }
  for (const Command* action :
       {CommandsInfo::GetBrowserActionCommand(&extension),
        CommandsInfo::GetPageActionCommand(&extension),
        CommandsInfo::GetActionCommand(&extension)}) {
    if (action && action->command_name() == name) {
      return action->accelerator();
    }
  }
  return ui::Accelerator();
}

// Gives the command `name`, which has no shortcut, `accelerator`, also when
// another of the add-on's commands has it. Returns false when it isn't the
// add-on's to take.
bool TakeShortcut(CommandService& service,
                  const Extension& extension,
                  const std::string& name,
                  const ui::Accelerator& accelerator,
                  bool global) {
  if (IsUnset(accelerator) || !FirefoxMayTakeBrowserShortcut(accelerator)) {
    return false;
  }
  // Two commands of any extensions may have the same media key.
  if (!accelerator.IsMediaKey()) {
    for (const std::string& other : CommandNames(extension)) {
      if (service.FindCommandByName(extension.id(), other).accelerator() ==
          accelerator) {
        service.UpdateKeybindingPrefs(extension.id(), other, std::string());
      }
    }
  }
  return service.AddKeybindingPref(accelerator, extension.id(), name,
                                   /*allow_overrides=*/false, global);
}

base::DictValue ReadDescriptions(content::BrowserContext* context,
                                 const Extension& extension) {
  const base::DictValue* descriptions =
      ExtensionPrefs::Get(context)->ReadPrefAsDict(
          extension.id(), kFirefoxCommandDescriptionsPref);
  return descriptions ? descriptions->Clone() : base::DictValue();
}

void WriteDescriptions(content::BrowserContext* context,
                       const Extension& extension,
                       base::DictValue descriptions) {
  ExtensionPrefs::Get(context)->UpdateExtensionPref(
      extension.id(), kFirefoxCommandDescriptionsPref,
      base::Value(std::move(descriptions)));
}

}  // namespace

bool HasFirefoxCommand(const Extension& extension, std::string_view name) {
  const base::DictValue* commands =
      extension.manifest()->available_values().FindDict(
          manifest_keys::kCommands);
  return commands && commands->contains(name);
}

std::string FirefoxCommandShortcut(content::BrowserContext* context,
                                   const Extension& extension,
                                   const std::string& name) {
  return ui::Command::AcceleratorToString(
      CommandService::Get(context)
          ->FindCommandByName(extension.id(), name)
          .accelerator());
}

void SetFirefoxCommandShortcut(content::BrowserContext* context,
                               const Extension& extension,
                               const std::string& name,
                               std::string_view shortcut) {
  CommandService& service = *CommandService::Get(context);
  Command command = service.FindCommandByName(extension.id(), name);
  ui::Accelerator accelerator =
      Command::StringToAccelerator(ChromiumShortcut(shortcut), name);
  if (!IsUnset(accelerator) && accelerator == command.accelerator()) {
    return;
  }
  // Without a shortcut, and marked as changed from the manifest's.
  service.UpdateKeybindingPrefs(extension.id(), name, std::string());
  TakeShortcut(service, extension, name, accelerator, command.global());
}

void SetFirefoxCommandDescription(content::BrowserContext* context,
                                  const Extension& extension,
                                  const std::string& name,
                                  const std::string& description) {
  base::DictValue descriptions = ReadDescriptions(context, extension);
  descriptions.Set(name, description);
  WriteDescriptions(context, extension, std::move(descriptions));
}

void ResetFirefoxCommand(content::BrowserContext* context,
                         const Extension& extension,
                         const std::string& name) {
  base::DictValue descriptions = ReadDescriptions(context, extension);
  if (descriptions.Remove(name)) {
    WriteDescriptions(context, extension, std::move(descriptions));
  }

  CommandService& service = *CommandService::Get(context);
  Command command = service.FindCommandByName(extension.id(), name);
  ui::Accelerator suggested = SuggestedShortcut(extension, name);
  if (!IsUnset(suggested) && suggested == command.accelerator()) {
    return;
  }
  // This also clears the mark of a shortcut that changed from the manifest's,
  // so that an update of the add-on may bring a new one.
  service.RemoveKeybindingPrefs(extension.id(), name);
  TakeShortcut(service, extension, name, suggested, command.global());
}

void SetFirefoxCommandDetails(content::BrowserContext* context,
                              const Extension& extension,
                              base::ListValue& commands) {
  const base::DictValue* named =
      extension.manifest()->FindDictPath(manifest_keys::kCommands);
  commands.EraseIf([named](const base::Value& command) {
    return !named || !named->Find(*command.GetDict().FindString("name"));
  });
  base::DictValue descriptions = ReadDescriptions(context, extension);
  for (base::Value& command : commands) {
    base::DictValue& result = command.GetDict();
    const std::string name = *result.FindString("name");
    const std::string* description = descriptions.FindString(name);
    if (!description) {
      description = FirefoxManifestCommandDescription(extension, name);
    }
    result.Set("description",
               description ? base::Value(*description) : base::Value());
    result.Set("shortcut", FirefoxCommandShortcut(context, extension, name));
  }
}

void DispatchFirefoxShortcutChange(content::BrowserContext* context,
                                   const Extension& extension,
                                   const std::string& name,
                                   const std::string& old_shortcut) {
  std::string new_shortcut = FirefoxCommandShortcut(context, extension, name);
  EventRouter* router = EventRouter::Get(context);
  if (!IsFirefoxAddOn(extension) || new_shortcut == old_shortcut || !router) {
    return;
  }
  base::DictValue change;
  change.Set("name", name);
  change.Set("newShortcut", new_shortcut);
  change.Set("oldShortcut", old_shortcut);
  base::ListValue args;
  args.Append(std::move(change));
  router->DispatchEventToExtension(
      extension.id(),
      std::make_unique<Event>(events::FOR_TEST, "commands.onChanged",
                              base::MakeRefCounted<EventArgs>(std::move(args)),
                              context));
}

}  // namespace extensions
