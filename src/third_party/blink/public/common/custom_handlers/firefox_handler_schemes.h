// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef THIRD_PARTY_BLINK_PUBLIC_COMMON_CUSTOM_HANDLERS_FIREFOX_HANDLER_SCHEMES_H_
#define THIRD_PARTY_BLINK_PUBLIC_COMMON_CUSTOM_HANDLERS_FIREFOX_HANDLER_SCHEMES_H_

#include <algorithm>
#include <string_view>

#include "base/strings/string_util.h"

namespace blink {

// Firefox add-ons (dubna's webextensions/README.md): the schemes that Firefox
// lets an add-on handle and IsValidCustomHandlerScheme() doesn't know: gopher:,
// and ext+ and web+ with more than letters after them, which is Firefox's
// ^(ext|web)\+[a-z0-9.+-]+$.
inline bool IsFirefoxHandlerScheme(std::string_view scheme) {
  if (!scheme.starts_with("ext+") && !scheme.starts_with("web+")) {
    return scheme == "gopher";
  }
  const std::string_view name = scheme.substr(4);
  return !name.empty() && std::ranges::all_of(name, [](char c) {
    return base::IsAsciiLower(c) || base::IsAsciiDigit(c) || c == '.' ||
           c == '+' || c == '-';
  });
}

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_PUBLIC_COMMON_CUSTOM_HANDLERS_FIREFOX_HANDLER_SCHEMES_H_
