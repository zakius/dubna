// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/common/firefox_commands.h"

#include <algorithm>
#include <string_view>
#include <vector>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "extensions/common/extension.h"
#include "extensions/common/manifest.h"
#include "extensions/common/manifest_constants.h"
#include "ui/base/accelerators/command_constants.h"

namespace extensions {

namespace {

// The platforms whose keys Firefox checks and uses (its commands.json).
constexpr std::string_view kFirefoxPlatforms[] = {
    ui::kKeybindingPlatformDefault, ui::kKeybindingPlatformMac,
    ui::kKeybindingPlatformLinux, ui::kKeybindingPlatformWin};

// Firefox's URL for its shortcut errors (Schemas.sys.mjs).
constexpr char kShortcutDetails[] =
    "For details see: "
    "https://developer.mozilla.org/en-US/Add-ons/WebExtensions/manifest.json/"
    "commands#Key_combinations";

// The keys of Firefox's ShortcutUtils.validate(): the media keys, which go
// alone, and the named keys that go with modifiers, as A to Z and 0 to 9 do.
constexpr std::string_view kMediaKeys[] = {"MediaNextTrack", "MediaPlayPause",
                                           "MediaPrevTrack", "MediaStop"};
constexpr std::string_view kNamedKeys[] = {
    "Comma",  "Period", "Home", "End", "PageUp", "PageDown", "Space",
    "Insert", "Delete", "Up",   "Down", "Left",  "Right"};

bool IsBasicKey(std::string_view key) {
  if (key.size() == 1) {
    return base::IsAsciiUpper(key[0]) || base::IsAsciiDigit(key[0]);
  }
  return std::ranges::contains(kNamedKeys, key);
}

// The number of function key `key` ("F5" is 5), or 0 if it isn't one.
int FunctionKeyNumber(std::string_view key) {
  int number = 0;
  if (key.size() < 2 || key.size() > 3 || key[0] != 'F' || key[1] == '0' ||
      !base::StringToInt(key.substr(1), &number)) {
    return 0;
  }
  return number;
}

// Firefox's name of modifier `token` (chromeModifierKeyMap), where Ctrl and
// Command are both "accel", or empty if Firefox doesn't know it.
std::string_view ModifierName(std::string_view token) {
  if (token == ui::kKeyAlt) {
    return "alt";
  }
  if (token == ui::kKeyCtrl || token == ui::kKeyCommand) {
    return "accel";
  }
  if (token == ui::kKeyMacCtrl) {
    return "control";
  }
  if (token == ui::kKeyShift) {
    return "shift";
  }
  return std::string_view();
}

// Firefox's error for `shortcut` in a manifest, as ShortcutUtils.validate()
// and Schemas.sys.mjs's manifestShortcutKey give it, or empty for a shortcut
// that Firefox takes.
std::string FirefoxShortcutError(std::string_view shortcut) {
  std::string_view trimmed =
      base::TrimWhitespaceASCII(shortcut, base::TRIM_ALL);
  if (std::ranges::contains(kMediaKeys, trimmed)) {
    return std::string();
  }
  std::vector<std::string_view> modifiers = base::SplitStringPiece(
      shortcut, "+", base::TRIM_WHITESPACE, base::SPLIT_WANT_ALL);
  // An empty shortcut is an empty key alone.
  std::string_view key;
  if (!modifiers.empty()) {
    key = modifiers.back();
    modifiers.pop_back();
  }

  std::string invalid = base::StrCat(
      {"Error: Value \"", shortcut,
       "\" must consist of either a combination of one or two modifiers, "
       "including a mandatory primary modifier and a key, separated by '+', "
       "or a media key. ",
       kShortcutDetails});
  std::vector<std::string_view> names;
  for (std::string_view modifier : modifiers) {
    names.push_back(ModifierName(modifier));
    if (names.back().empty()) {
      return invalid;
    }
  }
  // Firefox takes F13 to F19 only from the user, not from a manifest.
  int function_key = FunctionKeyNumber(key);
  if (function_key >= 13 && function_key <= 19) {
    return base::StrCat(
        {"Error: Value \"", shortcut,
         "\" must not include extended F13-F19 keys. F13-F19 keys can only be "
         "used for user-defined keyboard shortcuts in about:addons \"Manage "
         "Extension Shortcuts\". ",
         kShortcutDetails});
  }
  bool is_function_key = function_key >= 1 && function_key <= 12;
  // A key alone, or with Shift alone, is a function key; two modifiers
  // differ.
  if ((names.empty() && !is_function_key) ||
      (names.size() == 1 && names[0] == "shift" && !is_function_key) ||
      (names.size() == 2 && names[0] == names[1]) || names.size() > 2) {
    return invalid;
  }
  if (!IsBasicKey(key) && !is_function_key) {
    return invalid;
  }
  return std::string();
}

// `shortcut` with Command as Ctrl.
std::string ChromiumShortcut(std::string_view shortcut) {
  std::vector<std::string_view> tokens = base::SplitStringPiece(
      shortcut, "+", base::TRIM_WHITESPACE, base::SPLIT_WANT_ALL);
  for (std::string_view& token : tokens) {
    if (token == ui::kKeyCommand) {
      token = ui::kKeyCtrl;
    }
  }
  return base::JoinString(tokens, "+");
}

// `suggested_key`, of the command `name`, with Firefox's platforms and keys.
bool ReadFirefoxSuggestedKey(base::DictValue& suggested_key,
                             std::string_view name,
                             std::u16string* error) {
  base::DictValue keys;
  for (std::string_view platform : kFirefoxPlatforms) {
    const base::Value* key = suggested_key.Find(platform);
    if (!key) {
      continue;
    }
    // Command::Parse refuses a key that isn't a string.
    if (!key->is_string()) {
      keys.Set(platform, key->Clone());
      continue;
    }
    std::string shortcut_error = FirefoxShortcutError(key->GetString());
    if (!shortcut_error.empty()) {
      *error = base::UTF8ToUTF16(
          base::StrCat({"Reading manifest: Error processing commands.", name,
                        ".suggested_key.", platform, ": ", shortcut_error}));
      return false;
    }
    keys.Set(platform, ChromiumShortcut(key->GetString()));
  }
  suggested_key = std::move(keys);
  return true;
}

}  // namespace

bool ReadFirefoxCommands(const base::DictValue& commands,
                         base::DictValue* chromium_commands,
                         std::u16string* error) {
  *chromium_commands = commands.Clone();
  for (auto item : *chromium_commands) {
    base::DictValue* command = item.second.GetIfDict();
    base::DictValue* suggested_key =
        command ? command->FindDict(manifest_keys::kSuggestedKey) : nullptr;
    if (suggested_key &&
        !ReadFirefoxSuggestedKey(*suggested_key, item.first, error)) {
      return false;
    }
  }
  return true;
}

void SetFirefoxCommandDescriptions(const Extension& extension,
                                   base::ListValue& commands) {
  const base::DictValue* manifest_commands =
      extension.manifest()->available_values().FindDict(
          manifest_keys::kCommands);
  for (base::Value& command : commands) {
    base::DictValue& result = command.GetDict();
    const std::string* name = result.FindString("name");
    const base::DictValue* manifest_command =
        manifest_commands && name ? manifest_commands->FindDict(*name)
                                  : nullptr;
    const std::string* description =
        manifest_command
            ? manifest_command->FindString(manifest_keys::kDescription)
            : nullptr;
    if (description) {
      result.Set("description", *description);
    } else {
      result.Set("description", base::Value());
    }
  }
}

}  // namespace extensions
