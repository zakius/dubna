// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/tabs/firefox_tab_succession.h"

#include <set>
#include <vector>

#include "chrome/browser/extensions/api/tabs/tabs_util.h"
#include "chrome/browser/extensions/extension_tab_util.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/tabs/firefox_tab_successors.h"
#include "chrome/common/extensions/api/tabs.h"
#include "components/tabs/public/tab_interface.h"

namespace extensions {

namespace {

// Null for an unknown tab, for -1 and for a tab the add-on can't access.
::tabs::TabInterface* FindTab(const ExtensionFunction& function, int tab_id) {
  content::WebContents* contents = nullptr;
  if (!tabs_util::GetTabById(tab_id, function.browser_context(),
                             function.include_incognito_information(),
                             /*window_out=*/nullptr, &contents,
                             /*index_out=*/nullptr, /*error_out=*/nullptr)) {
    return nullptr;
  }
  return ::tabs::TabInterface::MaybeGetFromContents(contents);
}

}  // namespace

// Follows moveInSuccession() in Firefox's
// browser/components/extensions/parent/ext-tabs.js.
ExtensionFunction::ResponseAction TabsMoveInSuccessionFunction::Run() {
  std::optional<api::tabs::MoveInSuccession::Params> params =
      api::tabs::MoveInSuccession::Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);
  const std::vector<int>& tab_ids = params->tab_ids;
  const int reference_id = params->tab_id.value_or(-1);
  const bool append =
      params->options && params->options->append.value_or(false);
  const bool insert =
      params->options && params->options->insert.value_or(false);

  const std::set<int> unique_ids(tab_ids.begin(), tab_ids.end());
  if (unique_ids.size() != tab_ids.size()) {
    return RespondNow(Error("IDs must not occur more than once in tabIds"));
  }
  if ((append || insert) && unique_ids.contains(reference_id)) {
    return RespondNow(Error(
        "Value of tabId must not occur in tabIds if append or insert is true"));
  }

  FirefoxTabSuccessors& successors = FirefoxTabSuccessors::Get();
  ::tabs::TabInterface* const reference = FindTab(*this, reference_id);
  BrowserWindowInterface* window =
      reference ? reference->GetBrowserWindowInterface() : nullptr;

  ::tabs::TabInterface* previous = nullptr;
  ::tabs::TabInterface* last_successor = nullptr;
  if (!append) {
    last_successor = reference;
  } else {
    previous = reference;
    if (insert && reference) {
      last_successor = successors.SuccessorOf(*reference);
    }
  }

  ::tabs::TabInterface* first = nullptr;
  for (int tab_id : tab_ids) {
    ::tabs::TabInterface* const tab = FindTab(*this, tab_id);
    if (!tab) {
      continue;
    }
    if (!window) {
      window = tab->GetBrowserWindowInterface();
    } else if (tab->GetBrowserWindowInterface() != window) {
      continue;
    }
    successors.ReplaceInSuccession(*tab, successors.SuccessorOf(*tab));
    if (append && tab == last_successor) {
      last_successor = successors.SuccessorOf(*tab);
    }
    if (previous) {
      successors.SetSuccessor(*previous, tab);
    } else {
      first = tab;
    }
    previous = tab;
  }

  if (previous) {
    if (!append && insert && last_successor) {
      successors.ReplaceInSuccession(*last_successor, first);
    }
    successors.SetSuccessor(*previous, last_successor);
  }
  return RespondNow(NoArguments());
}

std::optional<std::string> SetFirefoxSuccessorTabId(
    const ExtensionFunction& function,
    ::tabs::TabInterface& tab,
    int successor_tab_id) {
  if (std::optional<std::string> error =
          FirefoxSuccessorTabIdError(function, tab, successor_tab_id)) {
    return error;
  }
  FirefoxTabSuccessors::Get().SetSuccessor(tab,
                                           FindTab(function, successor_tab_id));
  return std::nullopt;
}

std::optional<std::string> FirefoxSuccessorTabIdError(
    const ExtensionFunction& function,
    ::tabs::TabInterface& tab,
    int successor_tab_id) {
  if (successor_tab_id == -1) {
    return std::nullopt;
  }
  ::tabs::TabInterface* const successor = FindTab(function, successor_tab_id);
  if (!successor) {
    return "Invalid successorTabId";
  }
  if (successor->GetBrowserWindowInterface() !=
      tab.GetBrowserWindowInterface()) {
    return "Successor tab must be in the same window as the tab being updated";
  }
  return std::nullopt;
}

int FirefoxSuccessorTabId(const ::tabs::TabInterface* tab) {
  const ::tabs::TabInterface* const successor =
      tab ? FirefoxTabSuccessors::Get().SuccessorOf(*tab) : nullptr;
  return successor ? ExtensionTabUtil::GetTabId(successor->GetContents()) : -1;
}

}  // namespace extensions
