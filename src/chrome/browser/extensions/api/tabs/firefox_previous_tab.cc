// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/tabs/firefox_previous_tab.h"

#include "chrome/browser/extensions/extension_tab_util.h"
#include "chrome/browser/tab_list/tab_list_interface.h"

namespace extensions {

FirefoxPreviousTab::FirefoxPreviousTab() = default;

FirefoxPreviousTab::~FirefoxPreviousTab() = default;

std::optional<int> FirefoxPreviousTab::Activated(TabListInterface& tab_list,
                                                 tabs::TabInterface& tab) {
  // Forget the windows that closed.
  std::erase_if(active_tabs_,
                [](const auto& entry) { return !entry.second.Get(); });

  tabs::TabHandle& active =
      active_tabs_[ExtensionTabUtil::GetWindowIdOfTab(tab.GetContents())];
  tabs::TabInterface* const previous = active.Get();
  active = tab.GetHandle();
  if (!previous || previous == &tab ||
      tab_list.GetIndexOfTab(previous->GetHandle()) < 0) {
    return std::nullopt;
  }
  return ExtensionTabUtil::GetTabId(previous->GetContents());
}

bool FirefoxPreviousTab::IsActive(int window_id,
                                  const tabs::TabInterface& tab) const {
  const auto active = active_tabs_.find(window_id);
  return active != active_tabs_.end() && active->second == tab.GetHandle();
}

}  // namespace extensions
