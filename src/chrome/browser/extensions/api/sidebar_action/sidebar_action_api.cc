// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/sidebar_action/sidebar_action_api.h"

#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "chrome/browser/extensions/api/sidebar_action/firefox_sidebars.h"
#include "chrome/browser/extensions/extension_tab_util.h"
#include "chrome/browser/extensions/window_controller.h"
#include "chrome/browser/extensions/window_controller_list.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface_iterator.h"
#include "chrome/browser/ui/side_panel/side_panel_entry_id.h"
#include "chrome/browser/ui/side_panel/side_panel_entry_key.h"
#include "chrome/browser/ui/side_panel/side_panel_enums.h"
#include "chrome/browser/ui/side_panel/side_panel_registry.h"
#include "chrome/browser/ui/side_panel/side_panel_ui.h"
#include "extensions/browser/extension_action.h"
#include "extensions/common/firefox_web_popup.h"
#include "extensions/browser/icon_util.h"
#include "extensions/common/constants.h"
#include "extensions/common/extension.h"
#include "ui/gfx/image/image.h"
#include "ui/gfx/image/image_skia.h"
#include "url/gurl.h"
#include "url/origin.h"

// Follows Firefox's browser/components/extensions/parent/ext-sidebarAction.js.

namespace extensions {

namespace {

std::string InvalidWindowError(int window_id) {
  return base::StrCat({"Invalid window ID: ", base::NumberToString(window_id)});
}

// The window `window_id`, if the add-on may see it. windows.WINDOW_ID_CURRENT
// is the window that the call comes from, or the last focused one.
WindowController* FindWindow(ExtensionFunction& function, int window_id) {
  const WindowControllerList& windows = *WindowControllerList::GetInstance();
  return window_id == extension_misc::kCurrentWindowId
             ? windows.CurrentWindowForFunction(&function)
             : windows.FindWindowForFunctionByIdWithFilter(
                   &function, window_id, WindowController::kNoWindowFilter);
}

// The user's last focused window that can have a sidebar. Null if it is a
// private one that the add-on may not see: no other window opens instead.
BrowserWindowInterface* FindTopWindow(const ExtensionFunction& function) {
  Profile* const profile =
      Profile::FromBrowserContext(function.browser_context());
  BrowserWindowInterface* top = nullptr;
  ForEachCurrentBrowserWindowInterfaceOrderedByActivation(
      [&](BrowserWindowInterface* window) {
        if (window->GetType() != BrowserWindowInterface::TYPE_NORMAL ||
            !profile->IsSameOrParent(window->GetProfile())) {
          return true;
        }
        top = window;
        return false;
      });
  if (top && top->GetProfile() != profile &&
      !function.include_incognito_information()) {
    return nullptr;
  }
  return top;
}

SidePanelEntryKey GetSidePanelKey(const Extension& extension) {
  return SidePanelEntryKey(SidePanelEntryId::kExtension, extension.id());
}

bool IsSidebarOpen(BrowserWindowInterface& window, const Extension& extension) {
  const SidePanelUI* const side_panel = SidePanelUI::From(&window);
  return side_panel &&
         side_panel->IsSidePanelEntryShowing(GetSidePanelKey(extension));
}

}  // namespace

SidebarActionValueFunction::SidebarActionValueFunction()
    : tab_id_(FirefoxSidebars::kGlobal), window_id_(FirefoxSidebars::kGlobal) {}

SidebarActionValueFunction::~SidebarActionValueFunction() = default;

ExtensionFunction::ResponseAction SidebarActionValueFunction::Run() {
  EXTENSION_FUNCTION_VALIDATE(!args().empty() && args()[0].is_dict());
  const base::DictValue& details = args()[0].GetDict();
  const std::optional<int> tab_id = details.FindInt("tabId");
  const std::optional<int> window_id = details.FindInt("windowId");
  if (tab_id && window_id) {
    return RespondNow(
        Error("Only one of tabId and windowId can be specified."));
  }
  if (tab_id) {
    WindowController* window = nullptr;
    content::WebContents* contents = nullptr;
    if (!ExtensionTabUtil::GetTabById(*tab_id, browser_context(),
                                      include_incognito_information(), &window,
                                      &contents, /*tab_index=*/nullptr) ||
        !window) {
      return RespondNow(Error(
          base::StrCat({"Invalid tab ID: ", base::NumberToString(*tab_id)})));
    }
    tab_id_ = *tab_id;
    window_id_ = window->GetWindowId();
  } else if (window_id) {
    const WindowController* const window = FindWindow(*this, *window_id);
    if (!window) {
      return RespondNow(Error(InvalidWindowError(*window_id)));
    }
    window_id_ = window->GetWindowId();
  }
  return RunWithDetails(details);
}

int SidebarActionValueFunction::key() const {
  return tab_id_ != FirefoxSidebars::kGlobal ? tab_id_ : window_id_;
}

ExtensionFunction::ResponseAction SidebarActionSetTitleFunction::RunWithDetails(
    const base::DictValue& details) {
  // The bindings leave out a null, which clears the title.
  const std::string* const title = details.FindString("title");
  FirefoxSidebars::Get(browser_context())
      ->SetTitle(extension_id(), key(),
                 title ? std::make_optional(*title) : std::nullopt);
  return RespondNow(NoArguments());
}

ExtensionFunction::ResponseAction SidebarActionGetTitleFunction::RunWithDetails(
    const base::DictValue& details) {
  return RespondNow(
      WithArguments(*FirefoxSidebars::Get(browser_context())
                         ->GetValues(*extension(), window_id_, tab_id_)
                         .title));
}

ExtensionFunction::ResponseAction SidebarActionSetIconFunction::RunWithDetails(
    const base::DictValue& details) {
  // set_icon.js sends the images, or an empty path for Firefox's generic icon,
  // or neither to clear the icon.
  std::optional<gfx::Image> icon;
  if (const base::DictValue* const images = details.FindDict("imageData")) {
    gfx::ImageSkia image;
    EXTENSION_FUNCTION_VALIDATE(
        ParseIconFromCanvasDictionary(*images, &image) ==
        IconParseResult::kSuccess);
    if (image.isNull()) {
      return RespondNow(Error("Icon invalid."));
    }
    icon = gfx::Image(image);
  } else if (details.FindString("path")) {
    icon = ExtensionAction::FallbackIcon();
  }
  FirefoxSidebars::Get(browser_context())
      ->SetIcon(extension_id(), key(), std::move(icon));
  return RespondNow(NoArguments());
}

ExtensionFunction::ResponseAction SidebarActionSetPanelFunction::RunWithDetails(
    const base::DictValue& details) {
  // As in Firefox, an empty string clears the page as null does.
  std::optional<GURL> url;
  const std::string* const panel = details.FindString("panel");
  if (panel && !panel->empty()) {
    // Relative to the page that calls, as in Firefox.
    const url::Origin own = extension()->origin();
    const GURL& page =
        own.IsSameOriginWith(source_url()) ? source_url() : extension()->url();
    url = page.Resolve(*panel);
    // A web page is fine too, as in Firefox.
    if (!url->SchemeIsHTTPOrHTTPS() && !own.IsSameOriginWith(*url)) {
      return RespondNow(Error(base::StrCat(
          {"Access denied for URL ",
           url->is_valid() ? std::string_view(url->spec()) : *panel})));
    }
  }
  FirefoxSidebars::Get(browser_context())
      ->SetPanel(extension_id(), key(), std::move(url));
  return RespondNow(NoArguments());
}

ExtensionFunction::ResponseAction SidebarActionGetPanelFunction::RunWithDetails(
    const base::DictValue& details) {
  const auto values = FirefoxSidebars::Get(browser_context())
                          ->GetValues(*extension(), window_id_, tab_id_);
  return RespondNow(WithArguments(FirefoxActionURL(*extension(), *values.panel)));
}

ExtensionFunction::ResponseAction SidebarActionIsOpenFunction::Run() {
  EXTENSION_FUNCTION_VALIDATE(!args().empty() && args()[0].is_dict());
  const int window_id = args()[0]
                            .GetDict()
                            .FindInt("windowId")
                            .value_or(extension_misc::kCurrentWindowId);
  WindowController* const window = FindWindow(*this, window_id);
  if (!window) {
    return RespondNow(Error(InvalidWindowError(window_id)));
  }
  BrowserWindowInterface* const browser = window->GetBrowserWindowInterface();
  return RespondNow(
      WithArguments(browser && IsSidebarOpen(*browser, *extension())));
}

ExtensionFunction::ResponseAction SidebarActionShowFunction::Run() {
  if (!user_gesture()) {
    return RespondNow(Error(base::StrCat(
        {name(), " may only be called from a user input handler"})));
  }
  BrowserWindowInterface* const window = FindTopWindow(*this);
  if (!window) {
    return RespondNow(NoArguments());
  }
  SidePanelUI* const side_panel = SidePanelUI::From(window);
  const SidePanelEntryKey key = GetSidePanelKey(*extension());
  const bool is_open = IsSidebarOpen(*window, *extension());
  if (ShouldOpen(is_open)) {
    // Show() crashes for a panel that the window doesn't have.
    if (side_panel && SidePanelRegistry::From(window)->GetEntryForKey(key)) {
      side_panel->Show(key, SidePanelOpenTrigger::kExtension);
    }
  } else if (is_open) {
    // Without the animation, as the panel counts as shown until that ends: an
    // isOpen() or toggle() right after this call would find it open.
    side_panel->Close(SidePanelEntryHideReason::kSidePanelClosed,
                      /*suppress_animations=*/true);
  }
  return RespondNow(NoArguments());
}

bool SidebarActionOpenFunction::ShouldOpen(bool is_open) const {
  return true;
}

bool SidebarActionCloseFunction::ShouldOpen(bool is_open) const {
  return false;
}

bool SidebarActionToggleFunction::ShouldOpen(bool is_open) const {
  return !is_open;
}

}  // namespace extensions
