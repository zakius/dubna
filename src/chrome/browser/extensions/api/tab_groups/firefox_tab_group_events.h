// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_TAB_GROUPS_FIREFOX_TAB_GROUP_EVENTS_H_
#define CHROME_BROWSER_EXTENSIONS_API_TAB_GROUPS_FIREFOX_TAB_GROUP_EVENTS_H_

#include "base/values.h"
#include "build/build_config.h"
#include "components/tab_groups/tab_group_id.h"
#include "extensions/browser/event_router.h"

class TabStripModel;

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): which tabGroups events
// they get. In Firefox a group that moves to another window keeps living:
// add-ons get one onMoved, after its tabs' onAttached. Chromium sends
// onRemoved, onCreated and onUpdated, and a tab manager would drop what it
// knows about the group. A new group sends only onCreated in Firefox, without
// an onUpdated.

// For an event that only Firefox add-ons get, or that they don't get.
Event::WillDispatchCallback OnlyForFirefoxAddOns();
Event::WillDispatchCallback ExceptForFirefoxAddOns();

// `args` of tabGroups.onRemoved with Firefox's second argument,
// {isWindowClosing}. Chrome extensions get the event without it.
Event::WillDispatchCallback WithFirefoxRemoveInfo(base::ListValue args,
                                                  bool is_window_closing);

#if !BUILDFLAG(IS_ANDROID)
// Whether `closed_group` closes because its last tabs go to a new group.
// Firefox sends the new group's onCreated first and then this onRemoved.
// TabStripModel closes the old group before it tells about the new one, which
// is already in its model, still without tabs.
bool IsFirefoxRegrouping(const TabStripModel& tab_strip,
                         const tab_groups::TabGroupId& closed_group);
#endif

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_TAB_GROUPS_FIREFOX_TAB_GROUP_EVENTS_H_
