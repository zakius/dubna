// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/common/firefox_host_permissions.h"

#include <algorithm>
#include <string_view>
#include <utility>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/manifest_constants.h"
#include "extensions/common/manifest_handlers/permissions_parser.h"
#include "extensions/common/permissions/permission_set.h"
#include "extensions/common/url_pattern.h"
#include "extensions/common/url_pattern_set.h"
#include "url/gurl.h"
#include "url/url_constants.h"

namespace extensions {

namespace {

// As Firefox's classifyPermission(): a permission's name is words of letters,
// digits and _, joined by dots. Anything else is a host pattern, valid or not.
bool IsPermissionName(std::string_view value) {
  for (std::string_view word : base::SplitStringPiece(
           value, ".", base::KEEP_WHITESPACE, base::SPLIT_WANT_ALL)) {
    if (word.empty()) {
      return false;
    }
    for (char c : word) {
      if (!base::IsAsciiAlphaNumeric(c) && c != '_') {
        return false;
      }
    }
  }
  return true;
}

bool HasPatternContaining(const URLPatternSet& patterns,
                          const URLPattern& wanted) {
  for (const URLPattern& pattern : patterns) {
    if (pattern.Contains(wanted)) {
      return true;
    }
  }
  return false;
}

bool HasWebHosts(const PermissionSet& permissions) {
  return std::ranges::any_of(permissions.explicit_hosts(),
                             [](const URLPattern& pattern) {
                               return pattern.MatchesScheme(url::kHttpScheme) ||
                                      pattern.MatchesScheme(url::kHttpsScheme);
                             });
}

}  // namespace

std::vector<std::string> TakeFirefoxHostPatterns(
    const Extension& extension,
    std::string_view key,
    std::vector<std::string>* unhandled) {
  std::vector<std::string> patterns;
  if (key != manifest_keys::kOptionalPermissions ||
      !IsFirefoxAddOn(extension)) {
    return patterns;
  }
  std::vector<std::string> names;
  for (std::string& value : *unhandled) {
    if (IsPermissionName(value)) {
      names.push_back(std::move(value));
    } else {
      patterns.push_back(std::move(value));
    }
  }
  *unhandled = std::move(names);
  return patterns;
}

bool IsQuietFirefoxHostPattern(const Extension& extension,
                               std::string_view pattern) {
  return IsFirefoxAddOn(extension) && pattern.starts_with("about:");
}

std::optional<std::string> FirefoxHostPermissionWarning(
    const Extension& extension,
    std::string_view key,
    size_t index,
    std::string_view pattern) {
  if (!IsFirefoxAddOn(extension) || !IsPermissionName(pattern) ||
      (key != manifest_keys::kHostPermissions &&
       key != manifest_keys::kOptionalHostPermissions)) {
    return std::nullopt;
  }
  // The choices of MatchPattern in Firefox's manifest.json, as its
  // Schemas.sys.mjs lists them.
  return base::StrCat(
      {"Reading manifest: Warning processing ", key, ": Error processing ", key,
       ".", base::NumberToString(index), ": Value \"", pattern,
       "\" must either: be one of [\"<all_urls>\"], must either [match the "
       "pattern "
       R"(/^(https?|wss?|file|ftp|\*):\/\/(\*|\*\.[^*/]+|[^*/]+)\/.*$/, or )"
       R"(match the pattern /^file:\/\/\/.*$/], or match the pattern )"
       R"(/^resource:\/\/(\*|\*\.[^*/]+|[^*/]+)\/.*$|^about:/)"});
}

bool MatchesAllWebUrls(const URLPatternSet& patterns) {
  return HasPatternContaining(
             patterns, URLPattern(URLPattern::SCHEME_HTTP, "http://*/*")) &&
         HasPatternContaining(
             patterns, URLPattern(URLPattern::SCHEME_HTTPS, "https://*/*"));
}

bool HasCrossOriginContentScripts(const Extension& extension) {
  return IsFirefoxAddOn(extension) && extension.manifest_version() == 2 &&
         (HasWebHosts(PermissionsParser::GetRequiredPermissions(&extension)) ||
          HasWebHosts(PermissionsParser::GetOptionalPermissions(&extension)));
}

bool ContentScriptsLoadOwnFiles(const Extension& extension) {
  return IsFirefoxAddOn(extension) && extension.manifest_version() == 2;
}

bool IsFirefoxOptionalSite(const Extension& extension, const GURL& url) {
  return IsFirefoxAddOn(extension) && extension.manifest_version() >= 3 &&
         PermissionsParser::GetOptionalPermissions(&extension)
             .explicit_hosts()
             .MatchesURL(url);
}

}  // namespace extensions
