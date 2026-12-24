// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/tabs/firefox_group_tabs.h"

#include <algorithm>

#include "base/auto_reset.h"
#include "chrome/browser/extensions/api/tabs/firefox_move_tabs.h"
#include "chrome/browser/extensions/api/tabs/tabs_util.h"
#include "chrome/browser/extensions/window_controller.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/tab_list/tab_list_interface.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "extensions/browser/extension_function.h"
#include "ui/gfx/range/range.h"

namespace extensions {

namespace {

bool g_arranging_group = false;

}  // namespace

std::optional<std::string> FirefoxGroupPrivacyError(
    WindowController& target,
    const std::vector<WindowController*>& tab_windows) {
  const bool is_private = target.profile()->IsOffTheRecord();
  for (WindowController* window : tab_windows) {
    if (window->profile()->IsOffTheRecord() != is_private) {
      return is_private ? "Cannot move non-private tabs to private window"
                        : "Cannot move private tabs to non-private window";
    }
  }
  return std::nullopt;
}

// Follows group() in Firefox's
// browser/components/extensions/parent/ext-tabs.js.
FirefoxGroupedTabs::FirefoxGroupedTabs(ExtensionFunction& function,
                                       const std::vector<int>& tab_ids,
                                       TabListInterface& tab_list,
                                       const tab_groups::TabGroupId& group)
    : tab_list_(tab_list) {
  const int group_start =
      group.is_empty()
          ? 0
          : static_cast<int>(tab_list.GetTabGroupTabIndices(group).start());
  std::vector<int> indices;
  for (int tab_id : tab_ids) {
    content::WebContents* contents = nullptr;
    if (!tabs_util::GetTabById(tab_id, function.browser_context(),
                               function.include_incognito_information(),
                               /*window_out=*/nullptr, &contents,
                               /*index_out=*/nullptr, /*error_out=*/nullptr)) {
      continue;
    }
    tabs::TabInterface* const tab =
        tabs::TabInterface::MaybeGetFromContents(contents);
    if (!tab || (!group.is_empty() && tab->GetGroup() == group)) {
      continue;
    }
    // A split view joins as one.
    const std::vector<tabs::TabInterface*> together = FirefoxTabsTogether(
        *TabListInterface::From(tab->GetBrowserWindowInterface()), *tab);
    const tabs::TabHandle handle = together[0]->GetHandle();
    if (std::ranges::contains(from_left_, handle) ||
        std::ranges::contains(from_right_, handle)) {
      continue;
    }
    const int index = tab_list.GetIndexOfTab(handle);
    const bool in_window = index >= 0;
    if (in_window && index < group_start) {
      from_left_.push_back(handle);
    } else {
      from_right_.push_back(handle);
    }
    if (!in_window) {
      continue;
    }
    for (int i = 0; i < static_cast<int>(together.size()); ++i) {
      indices.push_back(index + i);
    }
    if (group.is_empty() && !start_) {
      start_ = index;
      if (std::optional<tab_groups::TabGroupId> old_group = tab->GetGroup()) {
        const gfx::Range old_tabs = tab_list.GetTabGroupTabIndices(*old_group);
        if (index != static_cast<int>(old_tabs.start())) {
          start_ = static_cast<int>(old_tabs.end());
        }
      }
    }
  }
  if (start_) {
    // The group's own tabs leave their places first.
    const int insert_at = *start_;
    start_ = insert_at - static_cast<int>(std::ranges::count_if(
                             indices, [&](int i) { return i < insert_at; }));
  }
}

FirefoxGroupedTabs::~FirefoxGroupedTabs() = default;

void FirefoxGroupedTabs::Arrange(const tab_groups::TabGroupId& group) {
  if (start_) {
    base::AutoReset<bool> arranging(&g_arranging_group, true);
    tab_list_->MoveGroupTo(group, *start_);
  }
  Order(from_left_);
  Order(from_right_);
}

// The tabs are next to each other in the group.
void FirefoxGroupedTabs::Order(const std::vector<tabs::TabHandle>& tabs) {
  int next = tab_list_->GetTabCount();
  for (const tabs::TabHandle& tab : tabs) {
    const int index = tab_list_->GetIndexOfTab(tab);
    if (index < 0) {
      return;
    }
    next = std::min(next, index);
  }
  for (const tabs::TabHandle& handle : tabs) {
    tabs::TabInterface& tab =
        *tab_list_->GetTab(tab_list_->GetIndexOfTab(handle));
    MoveFirefoxTab(*tab_list_, tab, next);
    next += static_cast<int>(FirefoxTabsTogether(*tab_list_, tab).size());
  }
}

bool IsArrangingFirefoxGroup() {
  return g_arranging_group;
}

}  // namespace extensions
