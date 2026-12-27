// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/tabs/firefox_moved_tab_events.h"

#include <algorithm>
#include <memory>
#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/memory/scoped_refptr.h"
#include "base/time/time.h"
#include "base/values.h"
#include "build/build_config.h"
#include "chrome/browser/extensions/api/tabs/firefox_previous_tab.h"
#include "chrome/browser/extensions/api/tabs/tabs_event_router.h"
#include "chrome/browser/extensions/api/tabs/tabs_windows_api.h"
#include "chrome/browser/extensions/extension_tab_util.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/tab_list/tab_list_interface.h"
#include "chrome/common/extensions/api/tabs.h"
#include "components/tabs/public/tab_collection.h"
#include "content/public/browser/web_contents.h"
#include "extensions/browser/extension_event_histogram_value.h"
#include "extensions/common/event_args.h"
#include "extensions/common/extension.h"

namespace extensions {

namespace {

bool IsForListener(FirefoxTabStatus::Audience audience,
                   content::BrowserContext* context,
                   mojom::ContextType target_context,
                   const Extension* extension,
                   const base::DictValue* listener_filter,
                   std::optional<base::ListValue>& event_args_out,
                   mojom::EventFilteringInfoPtr& event_filtering_info_out,
                   bool* dispatch_separate_event_out) {
  return FirefoxTabStatus::Reaches(audience, extension);
}

void SendToFirefoxAddOns(content::BrowserContext* context,
                         events::HistogramValue histogram_value,
                         const std::string& name,
                         base::ListValue args) {
  EventRouter* const event_router = EventRouter::Get(context);
  if (!event_router) {
    return;
  }
  auto event = std::make_unique<Event>(
      histogram_value, name, base::MakeRefCounted<EventArgs>(std::move(args)),
      context);
  event->will_dispatch_callback =
      ForFirefoxAudience(FirefoxTabStatus::Audience::kFirefoxAddOns);
  event_router->BroadcastEvent(std::move(event));
}

}  // namespace

FirefoxMovedTabEvents::FirefoxMovedTabEvents() = default;

FirefoxMovedTabEvents::~FirefoxMovedTabEvents() = default;

FirefoxTabStatus::Audience FirefoxMovedTabEvents::Detached(
    content::WebContents& contents,
    int index,
    const FirefoxPreviousTab& previous_tab) {
#if !BUILDFLAG(IS_ANDROID)
  const tabs::TabInterface* const tab =
      tabs::TabInterface::MaybeGetFromContents(&contents);
  const tabs::TabCollection* collection =
      tab ? tab->GetParentCollection() : nullptr;
  // Null for a tab that left alone.
  if (collection) {
    while (collection->GetParentCollection()) {
      collection = collection->GetParentCollection();
    }
    const int handle = collection->GetHandle().raw_value();
    auto moved = std::ranges::find(moved_, handle, &MovedTabs::collection);
    if (moved == moved_.end()) {
      moved = moved_.insert(moved_.end(), MovedTabs{.collection = handle});
    }
    const int window_id = ExtensionTabUtil::GetWindowIdOfTab(&contents);
    moved->tabs.push_back({.tab = tab->GetHandle(),
                           .old_window_id = window_id,
                           .old_index = index,
                           .was_active = previous_tab.IsActive(window_id, *tab),
                           .split = tab->GetSplit()});
    return FirefoxTabStatus::Audience::kOtherExtensions;
  }
#endif
  return FirefoxTabStatus::Audience::kAll;
}

FirefoxTabStatus::Audience FirefoxMovedTabEvents::Attached(
    content::WebContents& contents,
    int index) {
  for (MovedTabs& moved : moved_) {
    for (MovedTab& tab : moved.tabs) {
      if (tab.tab.Get() && tab.tab.Get()->GetContents() == &contents) {
        tab.new_window_id = ExtensionTabUtil::GetWindowIdOfTab(&contents);
        tab.new_index = index;
        return FirefoxTabStatus::Audience::kOtherExtensions;
      }
    }
  }
  return FirefoxTabStatus::Audience::kAll;
}

// Follows adoptTabGroup() and adoptSplitView() in Firefox's
// browser/components/tabbrowser/Tabbrowser.sys.mjs. The indices are those of
// Firefox, where the tabs before this one have moved and the others haven't.
std::vector<tabs::TabInterface*> FirefoxMovedTabEvents::SendArrived() {
  const auto arrived = std::ranges::find_if(moved_, [](const MovedTabs& moved) {
    return !std::ranges::contains(moved.tabs, -1, &MovedTab::new_index);
  });
  if (arrived == moved_.end()) {
    return {};
  }
  std::vector<MovedTab> tabs = std::move(arrived->tabs);
  moved_.erase(arrived);

  std::ranges::sort(tabs, {}, &MovedTab::new_index);
  // The active tab, with its split view, moves last.
  const auto active = std::ranges::find(tabs, true, &MovedTab::was_active);
  if (active != tabs.end()) {
    const MovedTab last = *active;
    std::ranges::stable_partition(tabs, [&](const MovedTab& tab) {
      return tab.tab != last.tab && (!last.split || tab.split != last.split);
    });
  }

  std::vector<tabs::TabInterface*> sent;
  for (auto tab = tabs.begin(); tab != tabs.end(); ++tab) {
    tabs::TabInterface* const moved = tab->tab.Get();
    CHECK(moved);
    content::WebContents* const contents = moved->GetContents();
    const int tab_id = ExtensionTabUtil::GetTabId(contents);

    api::tabs::OnDetached::DetachInfo detach_info;
    detach_info.old_window_id = tab->old_window_id;
    detach_info.old_position = tab->old_index;
    for (auto gone = tabs.begin(); gone != tab; ++gone) {
      detach_info.old_position -= gone->old_index < tab->old_index;
    }
    SendToFirefoxAddOns(contents->GetBrowserContext(), events::TABS_ON_DETACHED,
                        api::tabs::OnDetached::kEventName,
                        api::tabs::OnDetached::Create(tab_id, detach_info));

    api::tabs::OnAttached::AttachInfo attach_info;
    attach_info.new_window_id = tab->new_window_id;
    attach_info.new_position = tab->new_index;
    for (auto later = tab + 1; later != tabs.end(); ++later) {
      attach_info.new_position -= later->new_index < tab->new_index;
    }
    SendToFirefoxAddOns(contents->GetBrowserContext(), events::TABS_ON_ATTACHED,
                        api::tabs::OnAttached::kEventName,
                        api::tabs::OnAttached::Create(tab_id, attach_info));
    sent.push_back(moved);
  }
  return sent;
}

FirefoxTabStatus::Audience FirefoxMovedTabEvents::Activated(
    tabs::TabInterface& tab,
    TabsEventRouter& router) {
  if (!activations_) {
    if (moved_.empty()) {
      return FirefoxTabStatus::Audience::kAll;
    }
    HoldActivations();
    // `router` owns this, and so the timer.
    send_activations_.Start(
        FROM_HERE, base::TimeDelta(),
        base::BindOnce(&TabsEventRouter::SendFirefoxActivations,
                       base::Unretained(&router)));
  }
  activations_->push_back(
      {.tab = tab.GetHandle(),
       .window_id = ExtensionTabUtil::GetWindowIdOfTab(tab.GetContents())});
  return FirefoxTabStatus::Audience::kOtherExtensions;
}

void FirefoxMovedTabEvents::HoldActivations() {
  if (!activations_) {
    activations_.emplace();
  }
}

std::vector<tabs::TabInterface*> FirefoxMovedTabEvents::TakeActivations() {
  send_activations_.Stop();
  std::vector<tabs::TabInterface*> tabs;
  for (const Activation& activation :
       std::exchange(activations_, std::nullopt).value()) {
    tabs::TabInterface* const tab = activation.tab.Get();
    if (tab && ExtensionTabUtil::GetWindowIdOfTab(tab->GetContents()) ==
                   activation.window_id) {
      tabs.push_back(tab);
    }
  }
  return tabs;
}

void TabsEventRouter::HoldFirefoxActivations() {
  firefox_moved_tabs_.HoldActivations();
}

void TabsEventRouter::SendFirefoxActivations() {
  for (tabs::TabInterface* tab : firefox_moved_tabs_.TakeActivations()) {
    content::WebContents* const contents = tab->GetContents();
    // The generated ActiveInfo has no previousTabId, as in
    // OnActiveTabChanged().
    base::DictValue info;
    info.Set("tabId", ExtensionTabUtil::GetTabId(contents));
    info.Set("windowId", ExtensionTabUtil::GetWindowIdOfTab(contents));
    if (std::optional<int> previous_tab_id = firefox_previous_tab_.Activated(
            *TabListInterface::From(tab->GetBrowserWindowInterface()), *tab)) {
      info.Set("previousTabId", *previous_tab_id);
    }
    SendToFirefoxAddOns(contents->GetBrowserContext(),
                        events::TABS_ON_ACTIVATED,
                        api::tabs::OnActivated::kEventName,
                        base::ListValue().Append(std::move(info)));
  }
}

ScopedFirefoxActivationHold::ScopedFirefoxActivationHold(
    content::BrowserContext* context)
    // The regular profile's router also sends a private window's events, and a
    // private profile has no TabsWindowsAPI.
    : router_(TabsWindowsAPI::Get(
                  Profile::FromBrowserContext(context)->GetOriginalProfile())
                  ->tabs_event_router()) {
  if (router_) {
    router_->HoldFirefoxActivations();
  }
}

ScopedFirefoxActivationHold::~ScopedFirefoxActivationHold() {
  if (router_) {
    router_->SendFirefoxActivations();
  }
}

Event::WillDispatchCallback ForFirefoxAudience(
    FirefoxTabStatus::Audience audience) {
  return base::BindRepeating(&IsForListener, audience);
}

}  // namespace extensions
