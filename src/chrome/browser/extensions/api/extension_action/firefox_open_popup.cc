// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/extension_action/firefox_open_popup.h"

#include <optional>

#include "base/numerics/safe_conversions.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "build/build_config.h"
#include "chrome/browser/extensions/browser_window_util.h"
#include "chrome/browser/extensions/extension_tab_util.h"
#include "chrome/browser/extensions/window_controller.h"
#include "chrome/browser/extensions/window_controller_list.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/tab_list/tab_list_interface.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface_iterator.h"
#include "components/tabs/public/tab_interface.h"
#include "extensions/browser/extension_action.h"
#include "extensions/browser/extension_action_manager.h"
#include "extensions/browser/extension_function.h"
#include "extensions/common/constants.h"
#include "ui/base/base_window.h"

#if !BUILDFLAG(IS_ANDROID)
#include "ui/views/controls/menu/menu_controller.h"
#include "ui/views/widget/widget.h"
#include "ui/views/widget/widget_delegate.h"
#endif  // !BUILDFLAG(IS_ANDROID)

namespace extensions {

namespace {

// Firefox's messages.
constexpr char kNotFocused[] =
    "Cannot show popup for an inactive window, only for the currently focused "
    "window.";
constexpr char kDisabled[] = "Popup is disabled";
constexpr char kNoPopup[] = "No popup URL is set";

#if !BUILDFLAG(IS_ANDROID)
views::Widget::Widgets WidgetsOf(BrowserWindowInterface& window) {
  views::Widget* widget = views::Widget::GetWidgetForNativeWindow(
      window.GetWindow()->GetNativeWindow());
  return widget ? views::Widget::GetAllOwnedWidgets(widget->GetNativeView())
                : views::Widget::Widgets();
}
#endif  // !BUILDFLAG(IS_ANDROID)

// Whether the user is in `window`. An open bubble takes the focus from its
// window here; Firefox's panels don't.
bool IsFocused(BrowserWindowInterface& window) {
#if !BUILDFLAG(IS_ANDROID)
  // On X11, a window stays active until the server says that it lost the focus,
  // which is after windows.onFocusChanged has named the window that took it.
  if (GetLastActiveBrowserWindowInterfaceWithAnyProfile() != &window) {
    return false;
  }
  // A window that was just minimized may stay active for a moment too.
  if (window.GetWindow()->IsMinimized()) {
    return false;
  }
#endif  // !BUILDFLAG(IS_ANDROID)
  if (window.GetWindow()->IsActive()) {
    return true;
  }
#if !BUILDFLAG(IS_ANDROID)
  for (views::Widget* widget : WidgetsOf(window)) {
    if (widget->IsActive()) {
      return true;
    }
  }
#endif  // !BUILDFLAG(IS_ANDROID)
  return false;
}

}  // namespace

std::string FirefoxOpenPopupError(ExtensionFunction& function,
                                  const base::ListValue& args) {
  // A double, as the schema of browserAction.openPopup() takes any number:
  // Firefox has no window with an ID over 32 bits, and rejects.
  std::optional<double> window_id =
      !args.empty() && args[0].is_dict()
          ? args[0].GetDict().FindDouble("windowId")
          : std::nullopt;

  BrowserWindowInterface* window = nullptr;
  if (window_id) {
    WindowControllerList* windows = WindowControllerList::GetInstance();
    WindowController* controller = nullptr;
    if (*window_id == extension_misc::kCurrentWindowId) {
      controller = windows->CurrentWindowForFunction(&function);
    } else if (base::IsValueInRangeForNumericType<int>(*window_id)) {
      controller = windows->FindWindowForFunctionByIdWithFilter(
          &function, static_cast<int>(*window_id),
          WindowController::kNoWindowFilter);
    }
    window = controller ? controller->GetBrowserWindowInterface() : nullptr;
    if (!window) {
      return base::StrCat(
          {"Invalid window ID: ", base::NumberToString(*window_id)});
    }
  } else {
    window = browser_window_util::GetLastActiveNormalBrowserWithProfile(
        *Profile::FromBrowserContext(function.browser_context()),
        function.include_incognito_information());
  }
  if (!window || !IsFocused(*window)) {
    return kNotFocused;
  }

  ExtensionAction* action =
      ExtensionActionManager::Get(function.browser_context())
          ->GetExtensionAction(*function.extension());
  int tab_id = ExtensionTabUtil::GetTabId(
      TabListInterface::From(window)->GetActiveTab()->GetContents());
  if (!action->GetIsVisibleIgnoringDeclarative(tab_id)) {
    return kDisabled;
  }
  if (!action->HasPopup(tab_id)) {
    return kNoPopup;
  }
  return FirefoxOpenPanelError(*window);
}

std::string FirefoxOpenPanelError(BrowserWindowInterface& window) {
#if !BUILDFLAG(IS_ANDROID)
  if (views::MenuController::GetActiveInstance()) {
    return kFirefoxPanelIsOpen;
  }
  for (views::Widget* widget : WidgetsOf(window)) {
    // A hover card, like a tooltip, can't take the focus.
    if (widget->IsVisible() && !widget->IsClosed() && widget->CanActivate() &&
        widget->widget_delegate()->AsBubbleDialogDelegate()) {
      return kFirefoxPanelIsOpen;
    }
  }
#endif  // !BUILDFLAG(IS_ANDROID)
  return std::string();
}

}  // namespace extensions
