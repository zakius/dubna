// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/preference/firefox_setting_error.h"

#include "base/json/json_writer.h"
#include "base/strings/strcat.h"
#include "base/values.h"

namespace extensions {

std::string FirefoxInvalidValueError(const base::Value* value,
                                     std::string_view name) {
  std::string shown = "undefined";
  if (value) {
    shown = value->is_string() ? value->GetString()
                               : base::WriteJson(*value).value_or("");
  }
  return base::StrCat({shown, " is not a valid value for ", name, "."});
}

}  // namespace extensions
