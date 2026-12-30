// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/common/firefox_user_scripts.h"

#include "base/strings/strcat.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/manifest.h"
#include "extensions/common/url_pattern.h"
#include "url/gurl.h"

namespace extensions {

namespace {

constexpr std::string_view kWorldPrefix = "_firefox_user_script";

}  // namespace

std::string FirefoxUserScriptWorld(std::string_view script_id) {
  return base::StrCat({kWorldPrefix, script_id});
}

bool IsFirefoxUserScriptWorld(const std::optional<std::string>& world_id) {
  return world_id && world_id->starts_with(kWorldPrefix);
}

GURL FirefoxUserScriptsApiScript(const Extension& extension) {
  if (extension.manifest_version() > 2 || !IsFirefoxAddOn(extension)) {
    return GURL();
  }
  const std::string* path =
      extension.manifest()->FindStringPath("user_scripts.api_script");
  return path && !path->empty() ? extension.GetResourceURL(*path) : GURL();
}

bool IsFirefoxExtensionPattern(std::string_view pattern) {
  constexpr std::string_view prefix = "moz-extension://";
  if (!pattern.starts_with(prefix)) {
    return false;
  }
  URLPattern check(URLPattern::SCHEME_EXTENSION);
  return check.Parse(base::StrCat({"chrome-extension://",
                                   pattern.substr(prefix.size())})) ==
         URLPattern::ParseResult::kSuccess;
}

}  // namespace extensions
