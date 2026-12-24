// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/tabs/firefox_duplicate_tab.h"

#include <algorithm>
#include <memory>
#include <utility>

#include "build/build_config.h"
#include "chrome/browser/tab_list/tab_list_interface.h"
#include "components/tabs/public/tab_interface.h"

#if !BUILDFLAG(IS_ANDROID)
#include "chrome/browser/extensions/api/tabs/firefox_move_tabs.h"
#include "chrome/browser/sessions/session_service_base.h"
#include "chrome/browser/sessions/session_service_lookup.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/tabs/tab_enums.h"
#include "chrome/browser/ui/tabs/tab_muted_utils.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "components/tab_groups/tab_group_id.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/web_contents.h"
#include "ui/gfx/geometry/rect.h"
#endif

namespace extensions {

#if BUILDFLAG(IS_ANDROID)

::tabs::TabInterface* DuplicateTabAsFirefox(
    BrowserWindowInterface& browser,
    TabListInterface& tab_list,
    ::tabs::TabInterface& tab,
    const std::optional<api::tabs::Duplicate::Params::DuplicateProperties>&
        properties) {
  ::tabs::TabInterface* const previously_active = tab_list.GetActiveTab();
  ::tabs::TabInterface* const duplicate =
      tab_list.DuplicateTab(tab.GetHandle());
  if (!duplicate || tab_list.GetIndexOfTab(duplicate->GetHandle()) < 0) {
    return duplicate;
  }
  if (duplicate->IsPinned()) {
    tab_list.UnpinTab(duplicate->GetHandle());
  }
  if (properties && properties->index) {
    int pinned_tabs = 0;
    while (tab_list.GetTab(pinned_tabs)->IsPinned()) {
      ++pinned_tabs;
    }
    tab_list.MoveTab(duplicate->GetHandle(),
                     std::clamp(*properties->index, pinned_tabs,
                                tab_list.GetTabCount() - 1));
  }
  if (properties && !properties->active.value_or(true) && previously_active) {
    tab_list.ActivateTab(previously_active->GetHandle());
  }
  return duplicate;
}

#else

// Follows DuplicateTabAt() in chrome/browser/ui/browser_commands.cc.
::tabs::TabInterface* DuplicateTabAsFirefox(
    BrowserWindowInterface& browser,
    TabListInterface& tab_list,
    ::tabs::TabInterface& tab,
    const std::optional<api::tabs::Duplicate::Params::DuplicateProperties>&
        properties) {
  if (browser.GetType() != BrowserWindowInterface::TYPE_NORMAL) {
    // It gets a window of its own.
    return tab_list.DuplicateTab(tab.GetHandle());
  }
  TabStripModel& tab_strip = *browser.GetTabStripModel();
  int index =
      tab_strip.GetIndexOfTab(FirefoxTabsTogether(tab_list, tab).back()) + 1;
  if (properties && properties->index && *properties->index >= 0) {
    index = *properties->index;
  }
  index = std::clamp(index, tab_strip.IndexOfFirstNonPinnedTab(),
                     tab_strip.count());
  index = FirefoxInsertionIndex(tab_strip, index);
  // The tab strip moves the index into the group.
  std::optional<tab_groups::TabGroupId> group = tab.GetGroup();
  if (!group && index > 0 && index < tab_strip.count() &&
      tab_strip.GetTabGroupForTab(index - 1) ==
          tab_strip.GetTabGroupForTab(index)) {
    group = tab_strip.GetTabGroupForTab(index);
  }

  content::WebContents& original = *tab.GetContents();
  std::unique_ptr<content::WebContents> duplicate = original.Clone();
  content::WebContents* const contents = duplicate.get();
  // A copy of a muted tab is muted too, for the same reason.
  if (original.IsAudioMuted()) {
    const auto* const mute = LastMuteMetadata::FromWebContents(&original);
    if (mute && mute->reason != TabMutedReason::kNone) {
      SetTabAudioMuted(contents, true, mute->reason, mute->extension_id);
    }
  }
  int add_types = AddTabTypes::ADD_INHERIT_OPENER;
  if (!properties || properties->active.value_or(true)) {
    add_types |= AddTabTypes::ADD_ACTIVE;
  } else {
    contents->Resize(gfx::Rect(original.GetSize()));
    contents->WasHidden();
  }
  tab_strip.InsertWebContentsAt(index, std::move(duplicate), add_types, group);
  // A copy in the background would load only once the user opens it.
  contents->GetController().LoadIfNecessary();
  if (SessionServiceBase* session_service =
          GetAppropriateSessionServiceIfExisting(&browser)) {
    session_service->TabRestored(contents, /*pinned=*/false);
  }
  return ::tabs::TabInterface::GetFromContents(contents);
}

#endif

}  // namespace extensions
