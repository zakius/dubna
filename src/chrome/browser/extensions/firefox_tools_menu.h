// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_FIREFOX_TOOLS_MENU_H_
#define CHROME_BROWSER_EXTENSIONS_FIREFOX_TOOLS_MENU_H_

#include "base/memory/weak_ptr.h"
#include "chrome/browser/extensions/context_menu_matcher.h"
#include "ui/menus/simple_menu_model.h"

namespace content {
class BrowserContext;
class WebContents;
}  // namespace content

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): Firefox's Tools menu
// (ext-menus.js, menu_ToolsPopup), which shows the add-ons' items with the
// tools_menu context (MenuItem::FIREFOX_TOOLS_MENU). Only a Firefox add-on
// has such items: Chromium's view of the schema has no tools_menu. On
// desktop, oganesson's app menu's More tools is the Tools menu
// (firefox_tools_menu_model.h); Android has none.
//
// As in Firefox, the items come last, after a separator: an add-on's one
// item, or a submenu with the add-on's name that holds its items, in the
// order the add-ons were installed (FirefoxTabMenuExtensions()). Their
// documentUrlPatterns match the active tab's URL, and an item with
// targetUrlPatterns doesn't show (WithFirefoxDocumentUrl()). A click gives
// onClicked the active tab and its URL as pageUrl. The menu sends
// menus.onShown with the context "tools_menu" and onHidden, and refresh()
// rebuilds the items while it is open (firefox_menu_events.h). A private
// window's menu shows only the items of the add-ons allowed there.
class FirefoxToolsMenu : public ui::SimpleMenuModel::Delegate {
 public:
  // Appends the items to `model`, the Tools menu of a window of `context`
  // (off the record for a private window) whose active tab is `active_tab`
  // (may be null). The items' submenus take this as their delegate.
  FirefoxToolsMenu(content::BrowserContext* context,
                   content::WebContents* active_tab,
                   ui::SimpleMenuModel* model);
  FirefoxToolsMenu(const FirefoxToolsMenu&) = delete;
  FirefoxToolsMenu& operator=(const FirefoxToolsMenu&) = delete;
  ~FirefoxToolsMenu() override;

  // Whether `command_id` is an item of the add-ons, or an add-on's submenu.
  static bool IsCommand(int command_id);

  // The menu opens: onShown.
  void Shown();
  // The menu closes: onHidden, after the click that closed it has fired
  // onClicked.
  void Hidden();

  // ui::SimpleMenuModel::Delegate:
  bool IsCommandIdChecked(int command_id) const override;
  bool IsCommandIdEnabled(int command_id) const override;
  bool IsCommandIdVisible(int command_id) const override;
  void ExecuteCommand(int command_id, int event_flags) override;

 private:
  void SendHidden();

  // The tab may close while the menu is open.
  base::WeakPtr<content::WebContents> active_tab_;
  ContextMenuMatcher matcher_;
  base::WeakPtrFactory<FirefoxToolsMenu> weak_factory_{this};
};

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_FIREFOX_TOOLS_MENU_H_
