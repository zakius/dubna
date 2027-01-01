// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/common/firefox_web_request_filter.h"

#include <algorithm>

#include "extensions/common/constants.h"
#include "extensions/common/url_pattern.h"
#include "extensions/common/url_pattern_set.h"
#include "url/gurl.h"

namespace extensions {

bool MayMatchFirefoxFilter(const URLPatternSet& urls, const GURL& url) {
  return !url.SchemeIs(kExtensionScheme) ||
         std::ranges::any_of(urls, [&url](const URLPattern& pattern) {
           return pattern.scheme() == kExtensionScheme &&
                  pattern.MatchesURL(url);
         });
}

}  // namespace extensions
