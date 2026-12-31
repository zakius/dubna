// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/api/web_request/firefox_restricted_headers.h"

#include <string>
#include <vector>

#include "base/strings/string_util.h"

namespace extensions {

namespace {

using extension_web_request_api_helpers::ResponseHeader;

bool IsCsp(const ResponseHeader& header) {
  return base::EqualsCaseInsensitiveASCII(header.first,
                                          "content-security-policy");
}

bool IsRestricted(const ResponseHeader& header) {
  const std::string name = base::ToLowerASCII(header.first);
  return name == "cross-origin-embedder-policy" ||
         name == "cross-origin-opener-policy" ||
         name == "cross-origin-resource-policy" || name == "x-frame-options" ||
         name.starts_with("access-control-");
}

}  // namespace

void RemoveRestrictedHeaderChanges(
    extension_web_request_api_helpers::EventResponseDelta& delta) {
  std::erase_if(delta.added_response_headers, IsRestricted);
  std::erase_if(delta.deleted_response_headers,
                [](const ResponseHeader& header) {
                  return IsRestricted(header) || IsCsp(header);
                });
}

}  // namespace extensions
