// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/bindings/firefox_argument_errors.h"

#include "base/strings/stringprintf.h"
#include "extensions/renderer/bindings/firefox_schema_view.h"

namespace extensions {

void SetFirefoxIntegerBoundsError(v8::Local<v8::Context> context,
                                  int value,
                                  const std::optional<int>& minimum,
                                  const std::optional<int>& maximum,
                                  std::string* error) {
  if (!firefox_schema_view::IsFirefoxContext(context)) {
    return;
  }
  if (minimum && value < *minimum) {
    *error = base::StringPrintf("Integer %d is too small (must be at least %d)",
                                value, *minimum);
  } else if (maximum && value > *maximum) {
    *error = base::StringPrintf("Integer %d is too big (must be at most %d)",
                                value, *maximum);
  }
}

}  // namespace extensions
