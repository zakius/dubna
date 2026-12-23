// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/ui/tabs/firefox_tab_successors.h"

#include "chrome/browser/ui/tabs/tab_model.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/tabs/tab_strip_model_selection_state.h"
#include "components/tab_groups/tab_group_id.h"
#include "ui/gfx/range/range.h"

// static
FirefoxTabSuccessors& FirefoxTabSuccessors::Get() {
  static base::NoDestructor<FirefoxTabSuccessors> successors;
  return *successors;
}

FirefoxTabSuccessors::FirefoxTabSuccessors() = default;
FirefoxTabSuccessors::~FirefoxTabSuccessors() = default;

tabs::TabInterface* FirefoxTabSuccessors::SuccessorOf(
    const tabs::TabInterface& tab) const {
  auto it = successors_.find(tab.GetHandle());
  return it == successors_.end() ? nullptr : it->second.Get();
}

void FirefoxTabSuccessors::SetSuccessor(tabs::TabInterface& tab,
                                        tabs::TabInterface* successor) {
  if (!successor || successor == &tab) {
    successors_.erase(tab.GetHandle());
    return;
  }
  successors_.insert_or_assign(tab.GetHandle(), successor->GetHandle());
  TabStripModel* model = static_cast<tabs::TabModel&>(tab).owning_model();
  if (observed_.insert(model).second) {
    model->AddObserver(this);
  }
}

void FirefoxTabSuccessors::ReplaceInSuccession(const tabs::TabInterface& tab,
                                               tabs::TabInterface* successor) {
  for (auto it = successors_.begin(); it != successors_.end();) {
    if (it->second != tab.GetHandle()) {
      ++it;
    } else if (!successor || it->first == successor->GetHandle()) {
      it = successors_.erase(it);
    } else {
      it->second = successor->GetHandle();
      ++it;
    }
  }
}

std::optional<int> FirefoxTabSuccessors::IndexToActivate(
    const TabStripModel& model,
    const gfx::Range& closing) const {
  auto closes = [&closing](int index) {
    return closing.Contains(gfx::Range(index, index + 1));
  };
  const tabs::TabInterface* active = model.GetActiveTab();
  if (!active || !closes(model.active_index())) {
    return std::nullopt;
  }
  // When several tabs close at once, the tabs before this one are out of the
  // window already, but the observer hears of them only after the last one.
  std::set<const tabs::TabInterface*> passed = {active};
  tabs::TabInterface* successor = SuccessorOf(*active);
  while (successor && passed.insert(successor).second) {
    const int index = model.GetIndexOfTab(successor);
    if (index != TabStripModel::kNoTab && !closes(index)) {
      // A focused tab group hides the tabs outside of it.
      const std::optional<tab_groups::TabGroupId> focused_group =
          model.GetFocusedGroup();
      if (focused_group &&
          !tabs::TabStripModelSelectionState::IsTabValidInFocusedGroup(
              successor, focused_group)) {
        return std::nullopt;
      }
      return index;
    }
    successor = SuccessorOf(*successor);
  }
  return std::nullopt;
}

void FirefoxTabSuccessors::OnTabStripModelChanged(
    TabStripModel* tab_strip_model,
    const TabStripModelChange& change,
    const TabStripSelectionChange& selection) {
  if (change.type() != TabStripModelChange::kRemoved) {
    return;
  }
  for (const auto& removed : change.GetRemove()->contents) {
    ReplaceInSuccession(*removed.tab, SuccessorOf(*removed.tab));
    SetSuccessor(*removed.tab, nullptr);
  }
}

void FirefoxTabSuccessors::OnTabStripModelDestroyed(
    TabStripModel* tab_strip_model) {
  observed_.erase(tab_strip_model);
}
