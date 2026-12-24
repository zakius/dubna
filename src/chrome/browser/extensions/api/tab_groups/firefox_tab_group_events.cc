// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/tab_groups/firefox_tab_group_events.h"

#include <algorithm>
#include <optional>
#include <utility>

#include "base/functional/bind.h"
#include "base/memory/scoped_refptr.h"
#include "base/values.h"
#include "chrome/browser/extensions/api/tab_groups/tab_groups_event_router.h"
#include "chrome/common/extensions/api/tab_groups.h"
#include "extensions/browser/extension_event_histogram_value.h"
#include "extensions/common/event_args.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"

#if !BUILDFLAG(IS_ANDROID)
#include "chrome/browser/ui/tabs/tab_group_model.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "components/tabs/public/tab_group.h"
#endif

namespace extensions {

namespace {

bool IsForListener(bool for_firefox_add_ons,
                   content::BrowserContext* context,
                   mojom::ContextType target_context,
                   const Extension* extension,
                   const base::DictValue* listener_filter,
                   std::optional<base::ListValue>& event_args_out,
                   mojom::EventFilteringInfoPtr& event_filtering_info_out,
                   bool* dispatch_separate_event_out) {
  return (extension && IsFirefoxAddOn(*extension)) == for_firefox_add_ons;
}

bool GiveFirefoxArgs(const base::ListValue& firefox_args,
                     content::BrowserContext* context,
                     mojom::ContextType target_context,
                     const Extension* extension,
                     const base::DictValue* listener_filter,
                     std::optional<base::ListValue>& event_args_out,
                     mojom::EventFilteringInfoPtr& event_filtering_info_out,
                     bool* dispatch_separate_event_out) {
  if (extension && IsFirefoxAddOn(*extension)) {
    event_args_out = firefox_args.Clone();
  }
  return true;
}

}  // namespace

Event::WillDispatchCallback OnlyForFirefoxAddOns() {
  return base::BindRepeating(&IsForListener, true);
}

Event::WillDispatchCallback ExceptForFirefoxAddOns() {
  return base::BindRepeating(&IsForListener, false);
}

Event::WillDispatchCallback WithFirefoxRemoveInfo(base::ListValue args,
                                                  bool is_window_closing) {
  args.Append(base::DictValue().Set("isWindowClosing", is_window_closing));
  return base::BindRepeating(&GiveFirefoxArgs, std::move(args));
}

#if !BUILDFLAG(IS_ANDROID)
bool IsFirefoxRegrouping(const TabStripModel& tab_strip,
                         const tab_groups::TabGroupId& closed_group) {
  const TabGroupModel* const groups = tab_strip.group_model();
  return std::ranges::any_of(
      groups->ListTabGroups(), [&](const tab_groups::TabGroupId& group) {
        return group != closed_group && groups->GetTabGroup(group)->IsEmpty();
      });
}
#endif

void TabGroupsEventRouter::DispatchFirefoxGroupRemoved(
    const api::tab_groups::TabGroup& group) {
  auto args = base::MakeRefCounted<EventArgs>(
      api::tab_groups::OnRemoved::Create(group));
  args->data.Append(base::DictValue().Set("isWindowClosing", false));
  DispatchEvent(events::TAB_GROUPS_ON_REMOVED,
                api::tab_groups::OnRemoved::kEventName, std::move(args),
                OnlyForFirefoxAddOns());
}

}  // namespace extensions
