// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_FIREFOX_BOOKMARK_MENUS_H_
#define CHROME_BROWSER_EXTENSIONS_FIREFOX_BOOKMARK_MENUS_H_

#include <string>

#include "chrome/browser/extensions/context_menu_matcher.h"
#include "ui/menus/simple_menu_model.h"

namespace bookmarks {
class BookmarkNode;
}  // namespace bookmarks

namespace content {
class BrowserContext;
struct ContextMenuParams;
}  // namespace content

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): Firefox's bookmark
// context, which Chromium's menus don't have. A Firefox add-on's items with
// "bookmark" in their contexts show at the end of the context menu of a
// bookmark or a folder, for an add-on with the bookmarks permission, as in
// Firefox, also with documentUrlPatterns or targetUrlPatterns: the menu has
// no page or link, so Firefox doesn't read them. As the menu opens,
// menus.onShown gets the bookmark context and the node's bookmarkId. A click
// fires onClicked with the bookmarkId, and without a tab, a pageUrl or an
// activeTab grant. The bookmarkId is the node's ID as the bookmarks API gives
// it to the add-on (firefox_bookmark_ids.h).
//
// The browser's bookmark menus (the bookmark bar's, and later the bookmarks
// side panel's and the bookmark manager's) each make one of these for the
// node that their menu is for. The menu passes its own delegate's calls for
// the items' command IDs (ContextMenuMatcher::IsExtensionsCustomCommandId())
// to it, and calls Shown() and Hidden() as it opens and closes. It is also
// the delegate of the items' submenus.
class FirefoxBookmarkMenu : public ui::SimpleMenuModel::Delegate {
 public:
  // Appends the items for `node` to `model`, after a separator.
  FirefoxBookmarkMenu(content::BrowserContext* context,
                      ui::SimpleMenuModel* model,
                      const bookmarks::BookmarkNode& node);
  FirefoxBookmarkMenu(const FirefoxBookmarkMenu&) = delete;
  FirefoxBookmarkMenu& operator=(const FirefoxBookmarkMenu&) = delete;
  ~FirefoxBookmarkMenu() override;

  // The menu opened: menus.onShown.
  void Shown();
  // The menu closed: menus.onHidden.
  void Hidden();

  // ui::SimpleMenuModel::Delegate:
  bool IsCommandIdChecked(int command_id) const override;
  bool IsCommandIdEnabled(int command_id) const override;
  bool IsCommandIdVisible(int command_id) const override;
  void ExecuteCommand(int command_id, int event_flags) override;

 private:
  std::string bookmark_id_;
  ContextMenuMatcher matcher_;
};

// Whether `item` is a Firefox add-on's in the bookmark context, and the
// add-on has the bookmarks permission. Only a Firefox add-on can create such
// an item: the context is Firefox's.
bool IsFirefoxBookmarkItem(content::BrowserContext* context,
                           const MenuItem* item);

// The bookmarkId of a click in a bookmark's menu, which `params` carry; empty
// for a click in another menu.
void SetFirefoxBookmarkClickId(const std::string& bookmark_id,
                               content::ContextMenuParams& params);
std::string FirefoxBookmarkClickId(const content::ContextMenuParams& params);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_FIREFOX_BOOKMARK_MENUS_H_
