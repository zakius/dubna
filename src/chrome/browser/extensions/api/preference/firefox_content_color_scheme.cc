// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/preference/firefox_content_color_scheme.h"

#include <string>

#include "build/build_config.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/security_principal.h"
#include "content/public/common/url_constants.h"

#if !BUILDFLAG(IS_ANDROID)
#include "chrome/browser/accessibility/page_colors_controller.h"
#include "ui/color/color_provider_key.h"
#endif

namespace extensions {

std::optional<blink::mojom::PreferredColorScheme> FirefoxContentColorScheme(
    const PrefService& prefs,
    const content::SecurityPrincipal& page) {
  if (page.IsWebUI() || page.SchemeIs(content::kChromeDevToolsScheme)) {
    return std::nullopt;
  }
#if !BUILDFLAG(IS_ANDROID)
  // The user's own page colors decide then.
  if (PageColorsController::GetEffectivePageColors(prefs).forced_colors !=
      ui::ColorProviderKey::ForcedColors::kNone) {
    return std::nullopt;
  }
#endif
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
