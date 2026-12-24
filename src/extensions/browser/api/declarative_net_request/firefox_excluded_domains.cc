// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/api/declarative_net_request/firefox_excluded_domains.h"

#include <algorithm>

#include "url/url_util.h"

namespace extensions::declarative_net_request {

bool RemoveExcludedDomains(std::vector<std::string>& included,
                           const std::vector<std::string>& excluded) {
  if (included.empty()) {
    return true;
  }
  std::erase_if(included, [&excluded](const std::string& domain) {
    return std::ranges::any_of(excluded, [&domain](const std::string& other) {
      return url::DomainIs(domain, other);
    });
  });
  return !included.empty();
}

}  // namespace extensions::declarative_net_request
