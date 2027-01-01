// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/common/firefox_native_application.h"

#include "base/json/string_escape.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"

namespace extensions {

bool IsFirefoxNativeApplicationName(std::string_view name) {
  // A dot has to follow a word and come before one.
  bool after_word = false;
  for (const char c : name) {
    if (c == '.' && after_word) {
      after_word = false;
    } else if (base::IsAsciiAlphaNumeric(c) || c == '_') {
      after_word = true;
    } else {
      return false;
    }
  }
  return after_word;
}

std::string FirefoxNativeApplicationError(const Extension* extension,
                                          std::string_view name) {
  if (!extension || !IsFirefoxAddOn(*extension) ||
      IsFirefoxNativeApplicationName(name)) {
    return std::string();
  }
  return base::StrCat({"Type error for parameter application (String ",
                       base::GetQuotedJSONString(name),
                       R"( must match /^\w+(\.\w+)*$/))"});
}

}  // namespace extensions
