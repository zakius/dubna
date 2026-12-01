// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/tabs/firefox_moved_tab_window.h"

#include "chrome/browser/extensions/api/tabs/tabs_util.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/web_contents.h"
#include "extensions/browser/extension_function.h"
#include "extensions/common/firefox_add_on.h"

namespace extensions {

std::optional<std::string> SetFirefoxMovedTabIncognito(
    const ExtensionFunction& function,
    std::optional<api::windows::Create::Params::CreateData>& create_data) {
  if (!function.extension() || !IsFirefoxAddOn(*function.extension()) ||
      !create_data || !create_data->tab_id) {
    return std::nullopt;
  }
  content::WebContents* contents = nullptr;
  if (!tabs_util::GetTabById(*create_data->tab_id, function.browser_context(),
                             function.include_incognito_information(),
                             /*window_out=*/nullptr, &contents,
                             /*index_out=*/nullptr, /*error_out=*/nullptr)) {
    return std::nullopt;
  }
  bool tab_incognito = contents->GetBrowserContext()->IsOffTheRecord();
  if (create_data->incognito && *create_data->incognito != tab_incognito) {
    return "`incognito` property must match the incognito state of tab";
  }
  create_data->incognito = tab_incognito;
  return std::nullopt;
}

}  // namespace extensions
