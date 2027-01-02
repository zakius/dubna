// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/preference/firefox_content_color_scheme.h"

#include <string>

#include "components/prefs/pref_service.h"
#include "content/public/browser/security_principal.h"
#include "content/public/common/url_constants.h"

namespace extensions {

std::optional<blink::mojom::PreferredColorScheme> FirefoxContentColorScheme(
    const PrefService& prefs,
    const content::SecurityPrincipal& page) {
  if (page.IsWebUI() || page.SchemeIs(content::kChromeDevToolsScheme)) {
    return std::nullopt;
  }
  const std::string& scheme = prefs.GetString(kFirefoxContentColorScheme);
  if (scheme == "dark") {
    return blink::mojom::PreferredColorScheme::kDark;
  }
  if (scheme == "light") {
    return blink::mojom::PreferredColorScheme::kLight;
  }
  return std::nullopt;
}

}  // namespace extensions
