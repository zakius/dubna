// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/common/user_script_origin.h"

#include <algorithm>
#include <string>
#include <string_view>

#include "base/strings/pattern.h"
#include "base/strings/strcat.h"
#include "extensions/common/url_pattern_set.h"
#include "extensions/common/user_script.h"
#include "url/gurl.h"

namespace extensions {

namespace {

// Whether `glob` matches some string that starts with `start`: a first part of
// the glob takes all of `start`, and the rest can match what follows.
bool GlobMayMatchStart(std::string_view glob, std::string_view start) {
  // This runs for every page that loads, so a glob of any length must be
  // quick. One this long counts as a match.
  if (glob.size() > 1000) {
    return true;
  }
  for (size_t length = 0; length <= glob.size(); ++length) {
    if (base::MatchPattern(start, glob.substr(0, length))) {
      return true;
    }
  }
  return false;
}

bool GlobsMayMatchOrigin(const UserScript& script, const GURL& url) {
  // What all URLs of the origin start with, such as "https://example.com/".
  const std::string start = url.IsStandard()
                                ? url.GetWithEmptyPath().spec()
                                : base::StrCat({url.GetScheme(), ":"});
  return std::ranges::any_of(script.globs(), [&start](const std::string& glob) {
    return GlobMayMatchStart(glob, start);
  });
}

}  // namespace

bool UserScriptMayMatchOrigin(const UserScript& script, const GURL& url) {
  const bool patterns_match = script.url_patterns().MatchesSecurityOrigin(url);
  // As in MatchesURL(): a script of userScripts runs where its patterns or its
  // globs match, and any other where both do.
  if (script.GetSource() == UserScript::Source::kDynamicUserScript) {
    return patterns_match || GlobsMayMatchOrigin(script, url);
  }
  return patterns_match &&
         (script.globs().empty() || GlobsMayMatchOrigin(script, url));
}

}  // namespace extensions
