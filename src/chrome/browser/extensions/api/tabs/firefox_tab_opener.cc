// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/tabs/firefox_tab_opener.h"

#include "chrome/browser/extensions/api/tabs/tabs_event_router.h"
#include "chrome/browser/extensions/api/tabs/tabs_util.h"
#include "chrome/browser/extensions/api/tabs/tabs_windows_api.h"
#include "chrome/browser/extensions/extension_tab_util.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/tab_list/tab_list_interface.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "components/tabs/public/tab_interface.h"
#include "extensions/browser/extension_function.h"

namespace extensions {

std::optional<std::string> SetFirefoxOpenerTabId(
    const ExtensionFunction& function,
    ::tabs::TabInterface& tab,
    int opener_tab_id) {
  BrowserWindowInterface* const browser = tab.GetBrowserWindowInterface();
  TabListInterface* const tab_list =
      browser ? ExtensionTabUtil::GetEditableTabList(*browser) : nullptr;
  if (!tab_list) {
    return ExtensionTabUtil::kTabStripNotEditableError;
  }

  ::tabs::TabInterface* opener = nullptr;
  if (opener_tab_id != -1) {
    content::WebContents* contents = nullptr;
    std::string error;
    if (!tabs_util::GetTabById(opener_tab_id, function.browser_context(),
                               function.include_incognito_information(),
                               /*window_out=*/nullptr, &contents,
                               /*index_out=*/nullptr, &error)) {
      return error;
    }
    opener = ::tabs::TabInterface::MaybeGetFromContents(contents);
    if (opener == &tab) {
      return "Cannot set a tab's opener to itself.";
    }
    if (!opener || opener->GetBrowserWindowInterface() != browser) {
      return "Opener tab must be in the same window as the tab being updated";
    }
  }

  if (tab_list->GetOpenerForTab(tab.GetHandle()) == opener) {
    return std::nullopt;
  }
  tab_list->SetOpenerForTab(
      tab.GetHandle(), opener ? opener->GetHandle() : tabs::TabHandle::Null());
  // Null until an extension listens for a tabs event.
  if (TabsEventRouter* router = TabsWindowsAPI::Get(function.browser_context())
                                    ->tabs_event_router()) {
    router->OnFirefoxOpenerChanged(tab);
  }
  return std::nullopt;
}

}  // namespace extensions
