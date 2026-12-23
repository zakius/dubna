// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_UI_TABS_FIREFOX_TAB_SUCCESSORS_H_
#define CHROME_BROWSER_UI_TABS_FIREFOX_TAB_SUCCESSORS_H_

#include <map>
#include <optional>
#include <set>

#include "base/memory/raw_ptr.h"
#include "base/no_destructor.h"
#include "chrome/browser/ui/tabs/tab_strip_model_observer.h"
#include "components/tabs/public/tab_interface.h"

class TabStripModel;

namespace gfx {
class Range;
}

// Firefox add-ons (dubna's webextensions/README.md): Firefox's successor of a
// tab, the tab that becomes active when the active tab closes or leaves its
// window. Only Firefox add-ons set one, with tabs.moveInSuccession() and
// tabs.update()'s successorTabId, and all add-ons share it, as in Firefox.
//
// A tab and its successor are always in the same window: a tab that leaves
// the window hands its successor on to the tabs that had it as theirs, and
// loses its own.
class FirefoxTabSuccessors : public TabStripModelObserver {
 public:
  static FirefoxTabSuccessors& Get();

  FirefoxTabSuccessors(const FirefoxTabSuccessors&) = delete;
  FirefoxTabSuccessors& operator=(const FirefoxTabSuccessors&) = delete;

  // Null if `tab` has none.
  tabs::TabInterface* SuccessorOf(const tabs::TabInterface& tab) const;

  // `successor` is a tab of the same window. Null, or `tab` itself, clears.
  void SetSuccessor(tabs::TabInterface& tab, tabs::TabInterface* successor);

  // The tabs whose successor is `tab` get `successor` instead.
  void ReplaceInSuccession(const tabs::TabInterface& tab,
                           tabs::TabInterface* successor);

  // The index, before the removal, of the tab to activate when the tabs at
  // `closing` leave `model`. Null if the active tab stays or has no successor
  // that can take its place: Chromium's own choice applies then.
  std::optional<int> IndexToActivate(const TabStripModel& model,
                                     const gfx::Range& closing) const;

  // TabStripModelObserver:
  void OnTabStripModelChanged(
      TabStripModel* tab_strip_model,
      const TabStripModelChange& change,
      const TabStripSelectionChange& selection) override;
  void OnTabStripModelDestroyed(TabStripModel* tab_strip_model) override;

 private:
  friend class base::NoDestructor<FirefoxTabSuccessors>;

  FirefoxTabSuccessors();
  ~FirefoxTabSuccessors() override;

  std::map<tabs::TabHandle, tabs::TabHandle> successors_;
  // The windows that have had a tab with a successor.
  std::set<raw_ptr<TabStripModel>> observed_;
};

#endif  // CHROME_BROWSER_UI_TABS_FIREFOX_TAB_SUCCESSORS_H_
