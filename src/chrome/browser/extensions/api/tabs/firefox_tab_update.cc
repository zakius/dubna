// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/tabs/firefox_tab_update.h"

#include "build/build_config.h"
#include "chrome/browser/extensions/api/tabs/firefox_tab_opener.h"
#include "chrome/browser/extensions/extension_tab_util.h"
#include "components/tabs/public/tab_interface.h"
#include "extensions/browser/extension_function.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "url/gurl.h"
#include "url/origin.h"

#if !BUILDFLAG(IS_ANDROID)
#include "chrome/browser/extensions/api/tabs/firefox_tab_succession.h"
#endif

namespace extensions {

std::string ResolveFirefoxTabUrl(const ExtensionFunction& function,
                                 std::string url) {
  const Extension* const extension = function.extension();
  if (!extension || !IsFirefoxAddOn(*extension) || GURL(url).is_valid() ||
      !extension->origin().IsSameOriginWith(function.source_url())) {
    return url;
  }
  const GURL resolved = function.source_url().Resolve(url);
  return resolved.is_valid() ? resolved.spec() : url;
}

std::optional<std::string> FirefoxTabUpdateError(
    const ExtensionFunction& function,
    ::tabs::TabInterface& tab,
    const api::tabs::Update::Params::UpdateProperties& properties) {
  if (properties.url) {
    const auto url = ExtensionTabUtil::PrepareURLForNavigation(
        *properties.url, function.extension(), function.browser_context());
    if (!url.has_value()) {
      return url.error();
    }
  }
  if (properties.opener_tab_id) {
    if (std::optional<std::string> error =
            FirefoxOpenerTabIdError(function, tab, *properties.opener_tab_id)) {
      return error;
    }
  }
#if !BUILDFLAG(IS_ANDROID)
  if (properties.successor_tab_id) {
    return FirefoxSuccessorTabIdError(function, tab,
                                      *properties.successor_tab_id);
  }
#endif
  return std::nullopt;
}

}  // namespace extensions
