// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "url/firefox_url.h"

#include <algorithm>
#include <string>
#include <string_view>

#include "base/strings/strcat.h"

namespace url {

GURL ResolveFirefoxURL(const GURL& url) {
  constexpr std::string_view kPrefix = "moz-extension://";
  constexpr size_t kIdLength = 32;
  if (!url.is_valid() || !url.SchemeIs(kFirefoxAddOnScheme)) {
    return url;
  }
  const std::string_view spec = url.spec();
  if (!spec.starts_with(kPrefix) ||
      spec.size() < kPrefix.size() + kIdLength) {
    return url;
  }
  const std::string_view id = spec.substr(kPrefix.size(), kIdLength);
  const std::string_view rest = spec.substr(kPrefix.size() + kIdLength);
  const bool is_id = std::ranges::all_of(
      id, [](char c) { return c >= 'a' && c <= 'p'; });
  const bool ends_host = rest.empty() || rest.front() == '/' ||
                         rest.front() == '?' || rest.front() == '#';
  if (!is_id || !ends_host) {
    return url;
  }
  return GURL(base::StrCat({"chrome-extension://", id, rest}));
}

}  // namespace url
