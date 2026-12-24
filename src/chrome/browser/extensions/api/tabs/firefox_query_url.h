// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_QUERY_URL_H_
#define CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_QUERY_URL_H_

#include <string>
#include <vector>

#include "base/types/expected.h"
#include "extensions/common/url_pattern_set.h"

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): the `url` of a Firefox
// add-on's tabs.query(), or Firefox's error. "<all_urls>" leaves out the
// browser's own pages and those of add-ons, as in Firefox: tabs.query() finds
// them in Chromium. A pattern that names their scheme finds them in both.
base::expected<URLPatternSet, std::string> ParseFirefoxQueryUrl(
    const std::vector<std::string>& patterns);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_QUERY_URL_H_
