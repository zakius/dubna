// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/common/firefox_protocol_handlers.h"

#include <algorithm>
#include <string_view>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/manifest_handlers/protocol_handler_info.h"
#include "third_party/blink/public/common/custom_handlers/protocol_handler_utils.h"
#include "third_party/blink/public/common/security/protocol_handler_security_level.h"
#include "url/firefox_url.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace extensions {

namespace {

// Firefox's ^(ext|web)\+[a-z0-9.+-]+$, or a scheme that any handler may have.
bool IsAllowedScheme(std::string_view protocol) {
  if (protocol.starts_with("ext+") || protocol.starts_with("web+")) {
    const std::string_view name = protocol.substr(4);
    return !name.empty() && std::ranges::all_of(name, [](char c) {
      return base::IsAsciiLower(c) || base::IsAsciiDigit(c) || c == '.' ||
             c == '+' || c == '-';
    });
  }
  // No browser opens gopher: itself: the add-on loads without that handler.
  return protocol == "gopher" ||
         blink::IsValidCustomHandlerScheme(
             protocol, blink::ProtocolHandlerSecurityLevel::kExtensionFeatures);
}

}  // namespace

GURL ReadFirefoxProtocolHandler(const Extension& extension,
                                size_t index,
                                const std::string& protocol,
                                const std::string& uri_template,
                                std::u16string& error) {
  const std::string entry = base::StrCat(
      {"Error processing protocol_handlers.", base::NumberToString(index)});
  if (!IsAllowedScheme(protocol)) {
    error = base::UTF8ToUTF16(base::StrCat(
        {entry, ".protocol: An add-on can't handle \"", protocol, "\""}));
    return GURL();
  }
  const GURL url =
      url::ResolveFirefoxURL(extension.url().Resolve(uri_template));
  if (!url.is_valid() || (!url.SchemeIsHTTPOrHTTPS() &&
                          !extension.origin().IsSameOriginWith(url))) {
    error = base::UTF8ToUTF16(base::StrCat(
        {entry, ".uriTemplate: \"", uri_template,
         "\" must be a page of the add-on or a web address"}));
    return GURL();
  }
  return url;
}

bool IsFromFirefoxProtocolHandler(const Extension& extension, const GURL& url) {
  if (!IsFirefoxAddOn(extension)) {
    return false;
  }
  const ProtocolHandlersInfo* handlers =
      ProtocolHandlers::GetProtocolHandlers(extension);
  return handlers && std::ranges::any_of(*handlers, [&url](const auto& handler) {
           return url.scheme() == handler.protocol;
         });
}

}  // namespace extensions
