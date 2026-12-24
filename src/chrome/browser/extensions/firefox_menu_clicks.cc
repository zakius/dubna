// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/firefox_menu_clicks.h"

#include <string>

#include "chrome/browser/extensions/browser_window_util.h"
#include "chrome/browser/extensions/commands/firefox_sidebar_command.h"
#include "chrome/browser/extensions/context_menu_matcher.h"
#include "chrome/browser/extensions/firefox_action_click.h"
#include "chrome/browser/extensions/firefox_bookmark_menus.h"
#include "chrome/browser/extensions/firefox_menu_override.h"
#include "chrome/browser/extensions/firefox_menu_view_types.h"
#include "chrome/browser/extensions/firefox_page_action_buttons.h"
#include "chrome/browser/extensions/menu_manager.h"
#include "chrome/browser/ui/extensions/extensions_container.h"
#include "chrome/browser/ui/toolbar/toolbar_action_view_model.h"
#include "content/public/browser/context_menu_params.h"
#include "content/public/browser/web_contents.h"
#include "extensions/browser/view_type_utils.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/firefox_menus_permission.h"
#include "extensions/common/manifest_constants.h"
#include "extensions/common/mojom/view_type.mojom.h"
#include "ui/events/event_constants.h"

namespace extensions {

namespace {

// The toolbar action of `extension` in the window of `web_contents`, run as
// its keyboard shortcut runs it.
void RunToolbarAction(const Extension& extension,
                      content::WebContents& web_contents) {
  BrowserWindowInterface* browser =
      browser_window_util::GetBrowserForTabContents(web_contents);
  ExtensionsContainer* container =
      browser ? ExtensionsContainer::From(*browser) : nullptr;
  ToolbarActionViewModel* action =
      container ? container->GetActionForId(extension.id()) : nullptr;
  if (action) {
    action->ExecuteUserAction(
        ToolbarActionViewModel::InvocationSource::kCommand);
  }
}

// The page action of `extension` in the window of `web_contents`, run as its
// keyboard shortcut runs it.
void RunPageAction(const Extension& extension,
                   content::WebContents& web_contents) {
  BrowserWindowInterface* browser =
      browser_window_util::GetBrowserForTabContents(web_contents);
  FirefoxPageActionButtons* buttons =
      browser ? FirefoxPageActionButtons::From(*browser) : nullptr;
  if (buttons) {
    buttons->RunPageAction(extension);
  }
}

}  // namespace

bool RunFirefoxMenuCommand(const Extension* extension,
                           const MenuItem& item,
                           content::WebContents* web_contents) {
  if (!extension || !web_contents || !IsFirefoxAddOn(*extension)) {
    return false;
  }
  const std::string& command = item.firefox_command();
  const char* action_command =
      extension->manifest_version() >= 3
          ? manifest_values::kActionCommandEvent
          : manifest_values::kBrowserActionCommandEvent;
  if (command == action_command) {
    RunToolbarAction(*extension, *web_contents);
    return true;
  }
  if (command == manifest_values::kPageActionCommandEvent) {
    RunPageAction(*extension, *web_contents);
    return true;
  }
  if (IsFirefoxSidebarCommand(*extension, command)) {
    ToggleFirefoxSidebar(*extension, web_contents);
    return true;
  }
  return false;
}

void AddFirefoxClickData(const Extension* extension,
                         content::RenderFrameHost* frame,
                         const content::ContextMenuParams& params,
                         int event_flags,
                         base::DictValue& properties) {
  if (!extension || !IsFirefoxAddOn(*extension)) {
    return;
  }
  properties.Set("modifiers", FirefoxClickModifiers(event_flags));

  int button = 0;
  if (event_flags & ui::EF_MIDDLE_MOUSE_BUTTON) {
    button = 1;
  } else if (event_flags & ui::EF_RIGHT_MOUSE_BUTTON) {
    button = 2;
  }
  properties.Set("button", button);

  if (!params.unfiltered_link_url.is_empty()) {
    properties.Set("linkText", params.link_text);
  }
  // A link whose URL isn't valid is a link, with its URL as the page wrote it
  // (firefox_menu_items.h).
  if (params.unfiltered_link_url.is_empty() &&
      !params.invalid_link_url.empty()) {
    properties.Set("linkUrl", params.invalid_link_url);
    properties.Set("linkText", params.link_text);
  }

  // The text selected anywhere in the frame, as Firefox gives it
  // (ContextMenuParams::firefox_selection_text).
  if (!params.firefox_selection_text.empty()) {
    properties.Set("selectionText", params.firefox_selection_text);
  }

  // The ID of the element that the page's menu opened on, which
  // menus.getTargetElement takes, with Firefox's menus permission only
  // (firefox_menus_permission.h).
  if (params.firefox_target_element_id &&
      HasFirefoxMenusPermission(*extension)) {
    properties.Set("targetElementId", params.firefox_target_element_id);
  }

  std::string bookmark_id = FirefoxBookmarkClickId(params);
  if (!bookmark_id.empty()) {
    properties.Set("bookmarkId", bookmark_id);
  }

  // The view that a menu for a tab or a bookmark opened in
  // (firefox_menu_override.h), which has no frame here.
  std::string override_view_type = FirefoxMenuOverrideClickViewType(params);
  if (!override_view_type.empty()) {
    properties.Set("viewType", override_view_type);
  }

  if (!frame) {
    return;
  }
  content::WebContents* web_contents =
      content::WebContents::FromRenderFrameHost(frame);
  if (const char* view_type = FirefoxMenuViewType(web_contents)) {
    properties.Set("viewType", view_type);
  }
}

bool FirefoxClickWithoutTab(const Extension* extension,
                            content::RenderFrameHost* frame,
                            const base::DictValue& properties) {
  if (!extension || !IsFirefoxAddOn(*extension)) {
    return false;
  }
  if (properties.FindString("bookmarkId")) {
    return true;
  }
  if (!frame) {
    return false;
  }
  const mojom::ViewType view_type =
      GetViewType(content::WebContents::FromRenderFrameHost(frame));
  return view_type == mojom::ViewType::kExtensionSidePanel ||
         view_type == mojom::ViewType::kExtensionPopup;
}

bool ContextMenuMatcher::MiddleClickRuns(int command_id) const {
  const MenuItem* item = GetExtensionMenuItem(command_id);
  return item && item->firefox_add_on();
}

}  // namespace extensions
