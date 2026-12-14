// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/firefox_tools_menu.h"

#include <string>

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/task/single_thread_task_runner.h"
#include "chrome/browser/extensions/firefox_tab_menus.h"
#include "chrome/browser/extensions/menu_manager.h"
#include "content/public/browser/context_menu_params.h"
#include "content/public/browser/web_contents.h"

namespace extensions {

namespace {

// Only a Firefox add-on's item can have the context: Chromium's view of the
// schema has no tools_menu.
bool IsToolsMenuItem(const MenuItem* item) {
  return item->firefox_add_on() &&
         item->contexts().Contains(MenuItem::FIREFOX_TOOLS_MENU);
}

base::WeakPtr<content::WebContents> WeakTab(content::WebContents* tab) {
  if (!tab) {
    return nullptr;
  }
  return tab->GetWeakPtr();
}

}  // namespace

FirefoxToolsMenu::FirefoxToolsMenu(content::BrowserContext* context,
                                   content::WebContents* active_tab,
                                   ui::SimpleMenuModel* model)
    : active_tab_(WeakTab(active_tab)),
      matcher_(context,
               this,
               model,
               WithFirefoxDocumentUrl(base::BindRepeating(&IsToolsMenuItem),
                                      active_tab)) {
  size_t start = model->GetItemCount();
  int index = 0;
  for (const MenuItem::ExtensionKey& key : FirefoxTabMenuExtensions(context)) {
    matcher_.AppendExtensionItems(key, std::u16string(), &index,
                                  /*is_action_menu=*/false);
  }
  matcher_.FirefoxItemsAppended(start, std::u16string(),
                                /*is_action_menu=*/false);
}

FirefoxToolsMenu::~FirefoxToolsMenu() = default;

// static
bool FirefoxToolsMenu::IsCommand(int command_id) {
  return ContextMenuMatcher::IsExtensionsCustomCommandId(command_id);
}

void FirefoxToolsMenu::Shown() {
  matcher_.FirefoxToolsMenuShown(active_tab_.get());
}

void FirefoxToolsMenu::Hidden() {
  // The menu hides before the click on its item runs, so onHidden waits, as
  // SimpleMenuModel::MenuWillClose() waits to call MenuClosed().
  base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(&FirefoxToolsMenu::SendHidden,
                                weak_factory_.GetWeakPtr()));
}

bool FirefoxToolsMenu::IsCommandIdChecked(int command_id) const {
  return matcher_.IsCommandIdChecked(command_id);
}

bool FirefoxToolsMenu::IsCommandIdEnabled(int command_id) const {
  return matcher_.IsCommandIdEnabled(command_id);
}

bool FirefoxToolsMenu::IsCommandIdVisible(int command_id) const {
  return matcher_.IsCommandIdVisible(command_id);
}

void FirefoxToolsMenu::ExecuteCommand(int command_id, int event_flags) {
  content::WebContents* tab = active_tab_.get();
  if (!tab) {
    return;
  }
  // Firefox's Tools menu has the active tab's URL as its pageUrl.
  content::ContextMenuParams params;
  params.page_url = tab->GetLastCommittedURL();
  matcher_.ExecuteCommand(command_id, tab, nullptr, params, event_flags);
}

void FirefoxToolsMenu::SendHidden() {
  matcher_.FirefoxMenuHidden();
}

}  // namespace extensions
