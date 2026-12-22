// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/common/firefox_locale_files.h"

#include <optional>
#include <string>
#include <vector>

#include "base/files/file_enumerator.h"
#include "base/files/file_util.h"
#include "base/i18n/language_tag.h"
#include "base/i18n/tag_converters.h"
#include "base/notreached.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/values.h"
#include "extensions/common/message_bundle.h"

namespace extensions {

namespace {

// String(value) in JavaScript, for a value read from a JSON file.
std::string JavaScriptString(const base::Value& value) {
  switch (value.type()) {
    case base::Value::Type::STRING:
      return value.GetString();
    case base::Value::Type::BOOLEAN:
      return value.GetBool() ? "true" : "false";
    case base::Value::Type::INTEGER:
      return base::NumberToString(value.GetInt());
    case base::Value::Type::DOUBLE:
      return base::NumberToString(value.GetDouble());
    case base::Value::Type::LIST: {
      // An array's text joins its items' with commas; null gives nothing.
      std::vector<std::string> items;
      for (const base::Value& item : value.GetList()) {
        items.push_back(item.is_none() ? std::string()
                                       : JavaScriptString(item));
      }
      return base::JoinString(items, ",");
    }
    case base::Value::Type::DICT:
      return "[object Object]";
    case base::Value::Type::NONE:
    case base::Value::Type::BINARY:
      return "null";
  }
  NOTREACHED();
}

}  // namespace

std::string FirefoxPlaceholderContent(const base::Value& placeholder) {
  const base::Value* content =
      placeholder.is_dict()
          ? placeholder.GetDict().Find(MessageBundle::kContentKey)
          : nullptr;
  return content ? JavaScriptString(*content) : std::string();
}

base::FilePath FirefoxLocaleFolder(const base::FilePath& locales_path,
                                   const base::i18n::LanguageTag& locale) {
  base::FilePath folder = locales_path.AppendASCII(locale.ToLegacyICUFormat());
  if (base::PathExists(folder)) {
    return folder;
  }
  base::FileEnumerator folders(locales_path, /*recursive=*/false,
                               base::FileEnumerator::DIRECTORIES);
  for (folder = folders.Next(); !folder.empty(); folder = folders.Next()) {
    std::string name = folder.BaseName().MaybeAsASCII();
    base::ReplaceChars(name, "_", "-", &name);
    if (base::EqualsCaseInsensitiveASCII(name, locale.tag_string())) {
      return folder;
    }
  }
  return base::FilePath();
}

base::FilePath FirefoxDefaultLocaleFolder(const base::FilePath& locales_path,
                                          const std::string& default_locale) {
  base::FilePath folder = locales_path.AppendASCII(default_locale);
  if (base::PathExists(folder)) {
    return folder;
  }
  std::optional<base::i18n::LanguageTag> locale =
      base::i18n::GetLanguageTagFromString(default_locale);
  return locale ? FirefoxLocaleFolder(locales_path, *locale) : base::FilePath();
}

}  // namespace extensions
