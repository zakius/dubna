// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/common/firefox_restricted_sites.h"

#include <algorithm>

#include "url/gurl.h"
#include "url/origin.h"

namespace extensions {

namespace {

constexpr std::string_view kHosts[] = {
    "accounts-static.cdn.mozilla.net", "addons.cdn.mozilla.net",
    "addons.mozilla.org",              "api.accounts.firefox.com",
    "content.cdn.mozilla.net",         "discovery.addons.mozilla.org",
    "oauth.accounts.firefox.com",      "profile.accounts.firefox.com",
    "support.mozilla.org",             "sync.services.mozilla.com",
};

}  // namespace

base::span<const std::string_view> FirefoxRestrictedHosts() {
  return kHosts;
}

bool IsFirefoxRestrictedSite(const GURL& url) {
  std::string_view host = url.host();
  // A blob: URL has its site inside. A host may end in a dot.
  const url::Origin origin =
      host.empty() ? url::Origin::Create(url) : url::Origin();
  if (host.empty()) {
    host = origin.host();
  }
  if (host.ends_with('.')) {
    host.remove_suffix(1);
  }
  return std::ranges::contains(kHosts, host);
}

}  // namespace extensions
