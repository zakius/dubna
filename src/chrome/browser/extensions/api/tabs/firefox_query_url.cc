// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/tabs/firefox_query_url.h"

#include "base/strings/strcat.h"
#include "extensions/common/url_pattern.h"

namespace extensions {

namespace {

// The schemes of Firefox's "<all_urls>" (MatchPattern.cpp).
constexpr int kAllUrlsSchemes =
    URLPattern::SCHEME_HTTP | URLPattern::SCHEME_HTTPS | URLPattern::SCHEME_WS |
    URLPattern::SCHEME_WSS | URLPattern::SCHEME_FILE | URLPattern::SCHEME_FTP |
    URLPattern::SCHEME_DATA;

}  // namespace

base::expected<URLPatternSet, std::string> ParseFirefoxQueryUrl(
    const std::vector<std::string>& patterns) {
  URLPatternSet set;
  for (const std::string& text : patterns) {
    URLPattern pattern(text == URLPattern::kAllUrlsPattern
                           ? kAllUrlsSchemes
                           : static_cast<int>(URLPattern::SCHEME_ALL));
    if (pattern.Parse(text) != URLPattern::ParseResult::kSuccess) {
      return base::unexpected(base::StrCat({"Invalid url pattern: ", text}));
    }
    set.AddPattern(pattern);
  }
  return set;
}

}  // namespace extensions
