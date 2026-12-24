// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/tabs/firefox_duplicate_tab.h"

#include <algorithm>

#include "chrome/browser/tab_list/tab_list_interface.h"
#include "components/tabs/public/tab_interface.h"

namespace extensions {

void PlaceFirefoxDuplicate(
    TabListInterface& tab_list,
    ::tabs::TabInterface& duplicate,
    ::tabs::TabInterface* previously_active,
    const std::optional<api::tabs::Duplicate::Params::DuplicateProperties>&
        properties) {
  if (tab_list.GetIndexOfTab(duplicate.GetHandle()) < 0) {
    // The duplicate of a tab in an app's window has a window of its own.
    return;
  }
  if (duplicate.IsPinned()) {
    tab_list.UnpinTab(duplicate.GetHandle());
  }
  if (properties && properties->index) {
    int pinned_tabs = 0;
    while (tab_list.GetTab(pinned_tabs)->IsPinned()) {
      ++pinned_tabs;
    }
    tab_list.MoveTab(duplicate.GetHandle(),
                     std::clamp(*properties->index, pinned_tabs,
                                tab_list.GetTabCount() - 1));
  }
  if (properties && !properties->active.value_or(true) && previously_active) {
    tab_list.ActivateTab(previously_active->GetHandle());
  }
}

}  // namespace extensions
