// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_MOVED_TAB_EVENTS_H_
#define CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_MOVED_TAB_EVENTS_H_

#include <optional>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "base/timer/timer.h"
#include "chrome/browser/extensions/api/tabs/firefox_tab_status.h"
#include "components/split_tabs/split_tab_id.h"
#include "components/tabs/public/tab_interface.h"
#include "extensions/browser/event_router.h"

namespace content {
class BrowserContext;
class WebContents;
}  // namespace content

namespace extensions {

class FirefoxPreviousTab;
class TabsEventRouter;

// Firefox add-ons (dubna's webextensions/README.md): the order of the events
// when tabs move to another window. Firefox moves a group or split view tab by
// tab: each tab's onDetached comes right before its onAttached. Chromium moves
// it as one, so all its tabs leave before the first one arrives. The other
// extensions get Chromium's order, whoever moved the tabs. The router asks here
// for the audience of its own events.
class FirefoxMovedTabEvents {
 public:
  FirefoxMovedTabEvents();
  FirefoxMovedTabEvents(const FirefoxMovedTabEvents&) = delete;
  FirefoxMovedTabEvents& operator=(const FirefoxMovedTabEvents&) = delete;
  ~FirefoxMovedTabEvents();

  // The tab of `contents` left its window, where it was at `index`.
  FirefoxTabStatus::Audience Detached(content::WebContents& contents,
                                      int index,
                                      const FirefoxPreviousTab& previous_tab);

  // The tab of `contents` is now at `index` of its window.
  FirefoxTabStatus::Audience Attached(content::WebContents& contents,
                                      int index);

  // Once the last tab of a group or split view is in its new window, sends
  // Firefox add-ons the events of all its tabs. Returns these tabs.
  std::vector<tabs::TabInterface*> SendArrived();

  // `tab` is now the active tab of its window. While a group or split view is
  // on its way, as when the user drags it, the event waits until `router`'s
  // next task: in Firefox it comes after those of all the moved tabs.
  FirefoxTabStatus::Audience Activated(tabs::TabInterface& tab,
                                       TabsEventRouter& router);

  // From now on, Activated() keeps the tabs for TakeActivations().
  void HoldActivations();

  // The tabs that Activated() kept and that are still in the same window.
  std::vector<tabs::TabInterface*> TakeActivations();

 private:
  // A tab that left its window together with others.
  struct MovedTab {
    tabs::TabHandle tab;
    int old_window_id;
    int old_index;
    bool was_active;
    std::optional<split_tabs::SplitTabId> split;
    // -1 until it is in its new window.
    int new_window_id = -1;
    int new_index = -1;
  };

  // A group or split view on its way to another window.
  struct MovedTabs {
    // The handle of its collection of tabs.
    int collection;
    std::vector<MovedTab> tabs;
  };

  struct Activation {
    tabs::TabHandle tab;
    int window_id;
  };

  std::vector<MovedTabs> moved_;
  std::optional<std::vector<Activation>> activations_;
  // Ends the wait that Activated() began.
  base::OneShotTimer send_activations_;
};

// Firefox's tabs.move() and tabGroups.move() move all their tabs before they
// tell which tab is now active in the window that the tabs left. While this
// lives, Firefox add-ons get no onActivated; then they get those of tabs that
// didn't move away themselves.
class ScopedFirefoxActivationHold {
 public:
  explicit ScopedFirefoxActivationHold(content::BrowserContext* context);
  ScopedFirefoxActivationHold(const ScopedFirefoxActivationHold&) = delete;
  ScopedFirefoxActivationHold& operator=(const ScopedFirefoxActivationHold&) =
      delete;
  ~ScopedFirefoxActivationHold();

 private:
  // Null until an extension listens for a tabs event.
  const raw_ptr<TabsEventRouter> router_;
};

// Sends an event to `audience` only.
Event::WillDispatchCallback ForFirefoxAudience(
    FirefoxTabStatus::Audience audience);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_MOVED_TAB_EVENTS_H_
