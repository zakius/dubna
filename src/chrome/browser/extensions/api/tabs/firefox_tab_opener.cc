// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/tabs/firefox_tab_opener.h"

#include "base/types/expected.h"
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

namespace {

// Null for -1.
base::expected<::tabs::TabInterface*, std::string> FindOpener(
    const ExtensionFunction& function,
    ::tabs::TabInterface& tab,
    int opener_tab_id) {
  if (opener_tab_id == -1) {
    return nullptr;
  }
  content::WebContents* contents = nullptr;
  std::string error;
  if (!tabs_util::GetTabById(opener_tab_id, function.browser_context(),
                             function.include_incognito_information(),
                             /*window_out=*/nullptr, &contents,
                             /*index_out=*/nullptr, &error)) {
    return base::unexpected(error);
  }
  ::tabs::TabInterface* const opener =
      ::tabs::TabInterface::MaybeGetFromContents(contents);
  if (opener == &tab) {
    return base::unexpected("Cannot set a tab's opener to itself.");
  }
  if (!opener ||
      opener->GetBrowserWindowInterface() != tab.GetBrowserWindowInterface()) {
    return base::unexpected(
        "Opener tab must be in the same window as the tab being updated");
  }
  return opener;
}

}  // namespace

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
  const auto found = FindOpener(function, tab, opener_tab_id);
  if (!found.has_value()) {
    return found.error();
  }
  ::tabs::TabInterface* const opener = *found;

  if (tab_list->GetOpenerForTab(tab.GetHandle()) == opener) {
    return std::nullopt;
  }
  tab_list->SetOpenerForTab(
      tab.GetHandle(), opener ? opener->GetHandle() : tabs::TabHandle::Null());
  // Null until an extension listens for a tabs event. A private profile has no
  // TabsWindowsAPI: the regular one's router sends its windows' events too.
  if (TabsEventRouter* router =
          TabsWindowsAPI::Get(
              Profile::FromBrowserContext(function.browser_context())
                  ->GetOriginalProfile())
              ->tabs_event_router()) {
    router->OnFirefoxOpenerChanged(tab);
  }
  return std::nullopt;
}

std::optional<std::string> FirefoxOpenerTabIdError(
    const ExtensionFunction& function,
    ::tabs::TabInterface& tab,
    int opener_tab_id) {
  const auto found = FindOpener(function, tab, opener_tab_id);
  return found.has_value() ? std::nullopt : std::make_optional(found.error());
}

}  // namespace extensions
