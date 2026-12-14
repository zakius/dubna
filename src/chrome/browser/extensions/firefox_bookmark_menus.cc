// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/firefox_bookmark_menus.h"

#include "base/functional/bind.h"
#include "base/strings/string_number_conversions.h"
#include "chrome/browser/bookmarks/bookmark_model_factory.h"
#include "chrome/browser/extensions/api/bookmarks_core/firefox_bookmark_ids.h"
#include "chrome/browser/extensions/firefox_tab_menus.h"
#include "chrome/browser/extensions/menu_manager.h"
#include "components/bookmarks/browser/bookmark_node.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/context_menu_params.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/common/extension.h"
#include "extensions/common/mojom/api_permission_id.mojom-shared.h"
#include "extensions/common/permissions/permissions_data.h"

namespace extensions {

namespace {

// Where a click's ContextMenuParams carry the bookmarkId, in their
// properties for the embedder.
constexpr char kBookmarkIdProperty[] = "firefox_bookmark_id";

// A Firefox add-on's item in the bookmark context. Firefox shows it only for
// an add-on with the bookmarks permission. Only a Firefox add-on can create
// such an item: the context is Firefox's.
bool IsBookmarkItem(content::BrowserContext* context, const MenuItem* item) {
  if (!item->firefox_add_on() ||
      !item->contexts().Contains(MenuItem::FIREFOX_BOOKMARK)) {
    return false;
  }
  const Extension* extension =
      ExtensionRegistry::Get(context)->enabled_extensions().GetByID(
          item->extension_id());
  return extension && extension->permissions_data()->HasAPIPermission(
                          mojom::APIPermissionID::kBookmark);
}

// `node`'s ID as the bookmarks API gives it to a Firefox add-on.
std::string FirefoxBookmarkId(content::BrowserContext* context,
                              const bookmarks::BookmarkNode& node) {
  std::string id = base::NumberToString(node.id());
  bookmarks::BookmarkModel* model =
      BookmarkModelFactory::GetForBrowserContext(context);
  if (model) {
    ToFirefoxBookmarkId(*model, &id);
  }
  return id;
}

}  // namespace

FirefoxBookmarkMenu::FirefoxBookmarkMenu(content::BrowserContext* context,
                                         ui::SimpleMenuModel* model,
                                         const bookmarks::BookmarkNode& node)
    : bookmark_id_(FirefoxBookmarkId(context, node)),
      // Without a tab, an item with URL patterns matches nothing.
      matcher_(context,
               this,
               model,
               WithFirefoxDocumentUrl(
                   base::BindRepeating(&IsBookmarkItem,
                                       base::Unretained(context)),
                   /*tab=*/nullptr)) {
  // A unit test's profile has no MenuManager.
  if (!MenuManager::Get(context)) {
    return;
  }
  size_t start = model->GetItemCount();
  int index = 0;
  // In the order of the tab strip's menu, Firefox's.
  for (const MenuItem::ExtensionKey& key : FirefoxTabMenuExtensions(context)) {
    matcher_.AppendExtensionItems(key, std::u16string(), &index,
                                  /*is_action_menu=*/false);
  }
  matcher_.FirefoxItemsAppended(start, std::u16string(),
                                /*is_action_menu=*/false);
}

FirefoxBookmarkMenu::~FirefoxBookmarkMenu() = default;

void FirefoxBookmarkMenu::Shown() {
  matcher_.FirefoxBookmarkMenuShown(bookmark_id_);
}

void FirefoxBookmarkMenu::Hidden() {
  matcher_.FirefoxMenuHidden();
}

bool FirefoxBookmarkMenu::IsCommandIdChecked(int command_id) const {
  return matcher_.IsCommandIdChecked(command_id);
}

bool FirefoxBookmarkMenu::IsCommandIdEnabled(int command_id) const {
  return matcher_.IsCommandIdEnabled(command_id);
}

bool FirefoxBookmarkMenu::IsCommandIdVisible(int command_id) const {
  return matcher_.IsCommandIdVisible(command_id);
}

void FirefoxBookmarkMenu::ExecuteCommand(int command_id, int event_flags) {
  // No tab, no frame and no page: onClicked gets the bookmarkId alone
  // (AddFirefoxClickData(), FirefoxClickWithoutTab()), and no activeTab.
  content::ContextMenuParams params;
  params.properties[kBookmarkIdProperty] = bookmark_id_;
  matcher_.ExecuteCommand(command_id, /*web_contents=*/nullptr,
                          /*render_frame_host=*/nullptr, params, event_flags);
}

std::string FirefoxBookmarkClickId(const content::ContextMenuParams& params) {
  auto it = params.properties.find(kBookmarkIdProperty);
  if (it == params.properties.end()) {
    return std::string();
  }
  return it->second;
}

}  // namespace extensions
