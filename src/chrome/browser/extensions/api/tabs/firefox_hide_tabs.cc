// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/tabs/firefox_hide_tabs.h"

#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/types/expected.h"
#include "chrome/browser/extensions/api/tabs/firefox_hidden_tab.h"
#include "chrome/browser/extensions/api/tabs/tabs_util.h"
#include "chrome/browser/extensions/extension_tab_util.h"
#include "chrome/browser/extensions/window_controller.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/common/extensions/api/tabs.h"
#include "components/tabs/public/tab_interface.h"
#include "extensions/common/extension.h"

namespace extensions {

namespace {

// `tabIds` of a call, which is one ID or a list.
template <typename TabIds>
std::vector<int> ToList(const TabIds& tab_ids) {
  if (tab_ids.as_integer) {
    return {*tab_ids.as_integer};
  }
  return *tab_ids.as_integers;
}

// The tabs with `tab_ids`. As in Firefox, an ID that no tab has is an error
// before any tab is hidden or shown.
base::expected<std::vector<tabs::TabInterface*>, std::string> FindTabs(
    ExtensionFunction& function,
    const std::vector<int>& tab_ids) {
  std::vector<tabs::TabInterface*> tabs;
  for (int tab_id : tab_ids) {
    WindowController* window = nullptr;
    content::WebContents* contents = nullptr;
    std::string error;
    if (!tabs_util::GetTabById(tab_id, function.browser_context(),
                               function.include_incognito_information(),
                               &window, &contents, /*index_out=*/nullptr,
                               &error)) {
      return base::unexpected(std::move(error));
    }
    // A tab that isn't in a window, such as a prerendered page.
    if (!window) {
      continue;
    }
    if (!ExtensionTabUtil::IsTabStripEditable(*window->profile())) {
      return base::unexpected(ExtensionTabUtil::kTabStripNotEditableError);
    }
    tabs.push_back(tabs::TabInterface::GetFromContents(contents));
  }
  return tabs;
}

}  // namespace

ExtensionFunction::ResponseAction TabsHideFunction::Run() {
  std::optional<api::tabs::Hide::Params> params =
      api::tabs::Hide::Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);
  base::expected<std::vector<tabs::TabInterface*>, std::string> tabs =
      FindTabs(*this, ToList(params->tab_ids));
  if (!tabs.has_value()) {
    return RespondNow(Error(std::move(tabs.error())));
  }

  // Hiding one half of a split view hides the other, which may be in the list
  // too.
  std::erase_if(*tabs, [](const tabs::TabInterface* tab) {
    return IsFirefoxHiddenTab(*tab);
  });
  std::vector<int> hidden;
  for (tabs::TabInterface* tab : *tabs) {
    HideFirefoxTab(*tab, extension_id());
    const int id = ExtensionTabUtil::GetTabId(tab->GetContents());
    if (!IsFirefoxHiddenTab(*tab) || std::ranges::contains(hidden, id)) {
      continue;
    }
    // What the user does to the selected tabs doesn't reach a hidden one.
    TabStripModel* model = tab->GetBrowserWindowInterface()->GetTabStripModel();
    model->DeselectTabAt(model->GetIndexOfTab(tab));
    hidden.push_back(id);
  }
  return RespondNow(ArgumentList(api::tabs::Hide::Results::Create(hidden)));
}

ExtensionFunction::ResponseAction TabsShowFunction::Run() {
  std::optional<api::tabs::Show::Params> params =
      api::tabs::Show::Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);
  base::expected<std::vector<tabs::TabInterface*>, std::string> tabs =
      FindTabs(*this, ToList(params->tab_ids));
  if (!tabs.has_value()) {
    return RespondNow(Error(std::move(tabs.error())));
  }

  for (tabs::TabInterface* tab : *tabs) {
    ShowFirefoxTab(*tab);
  }
  return RespondNow(NoArguments());
}

}  // namespace extensions
