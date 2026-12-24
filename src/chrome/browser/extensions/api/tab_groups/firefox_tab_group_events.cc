// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/tab_groups/firefox_tab_group_events.h"

#include <optional>
#include <utility>

#include "base/functional/bind.h"
#include "base/values.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"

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

}  // namespace extensions
