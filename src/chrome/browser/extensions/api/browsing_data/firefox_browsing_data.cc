// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/browsing_data/firefox_browsing_data.h"

#include <string>

#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"

namespace extensions {

std::optional<base::ListValue> FirefoxHostnamesAsOrigins(
    const Extension* extension,
    const base::DictValue& options) {
  const base::ListValue* hostnames = options.FindList("hostnames");
  if (!extension || !IsFirefoxAddOn(*extension) || !hostnames) {
    return std::nullopt;
  }
  base::ListValue origins;
  for (const base::Value& hostname : *hostnames) {
    if (!hostname.is_string()) {
      continue;
    }
    origins.Append("https://" + hostname.GetString());
    origins.Append("http://" + hostname.GetString());
  }
  return origins;
}

}  // namespace extensions
