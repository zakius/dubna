// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/common/firefox_web_popup.h"

#include "build/build_config.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "url/gurl.h"

namespace extensions {

bool IsFirefoxWebPopup(const Extension& extension, const GURL& url) {
#if BUILDFLAG(IS_ANDROID)
  return false;
#else
  return url.SchemeIsHTTPOrHTTPS() && extension.manifest_version() < 3 &&
         IsFirefoxAddOn(extension);
#endif
}

bool IsFirefoxWebSidebar(const Extension& extension, const GURL& url) {
  return url.SchemeIsHTTPOrHTTPS() && IsFirefoxAddOn(extension);
}

}  // namespace extensions
