// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_FIREFOX_MENU_OVERRIDE_H_
#define CHROME_BROWSER_EXTENSIONS_FIREFOX_MENU_OVERRIDE_H_

#include <stddef.h>

#include <memory>
#include <string>

#include "base/memory/weak_ptr.h"
#include "extensions/common/extension_id.h"
#include "third_party/blink/public/mojom/context_menu/context_menu.mojom-shared.h"
#include "url/gurl.h"

namespace content {
class BrowserContext;
class RenderFrameHost;
class WebContents;
struct ContextMenuParams;
}  // namespace content

namespace extensions {

class Extension;
class MenuItem;

// Firefox add-ons (dubna's webextensions/README.md): the context menu of a
// Firefox add-on's page after menus.overrideContext(), as Firefox's
// ext-menus.js builds it (maybeOverrideContextData()). Tree Style Tab and
// Sidebery make the menus of the tabs in their sidebars so.
//
// The page calls it in its contextmenu event
// (extensions/renderer/api/firefox_menu_override_context.h), and the menu's
// ContextMenuParams bring it here. The menu shows, from the top:
//
// - the add-on's own items, all at the top level and without the add-on's
//   icon;
// - with showDefaults, the usual menu, with the other extensions' items at
//   its end. Firefox puts the add-on's items after its row of navigation
//   buttons, which this browser's menu doesn't have;
// - for a tab or a bookmark, the other extensions' items for it, as in the
//   tab strip's or a bookmark's menu.
//
// For a tab or a bookmark, the items are those that its own menu would have,
// and onShown and onClicked tell of it, with the page's view as viewType and
// its URL as frameUrl. An item with viewTypes is for menus of a page, so its
// documentUrlPatterns match the add-on's page.
struct FirefoxMenuOverride {
  FirefoxMenuOverride(blink::mojom::FirefoxMenuOverrideKind kind,
                      const ExtensionId& extension_id,
                      const GURL& view_url);
  FirefoxMenuOverride(const FirefoxMenuOverride&) = delete;
  FirefoxMenuOverride& operator=(const FirefoxMenuOverride&) = delete;
  ~FirefoxMenuOverride();

  // Whether the menu is for a tab or a bookmark, not for the page.
  bool HasOwnContext() const;

  // Whether the menu shows `item`, for a menu with an own context.
  bool Shows(content::BrowserContext* context, const MenuItem* item) const;

  const blink::mojom::FirefoxMenuOverrideKind kind;
  // The add-on that called overrideContext().
  const ExtensionId extension_id;
  // The page that the menu opened in.
  const GURL view_url;

  // The menu's tab, which may close while the menu is open, and its URL as
  // the menu opened.
  base::WeakPtr<content::WebContents> tab;
  GURL tab_url;
  // The tab that the add-on named doesn't exist. Then, as in Firefox, the
  // menu is the usual one without any extension's items.
  bool is_tab_missing = false;

  std::string bookmark_id;

  // The add-on's own items are the menu's first `item_count` entries.
  // `shows_items` is whether any of them shows, and `has_separator` whether
  // a separator follows them.
  size_t item_count = 0;
  bool shows_items = false;
  bool has_separator = false;
};

// The override that `params`, a menu's of `frame`, have, or null.
std::unique_ptr<FirefoxMenuOverride> GetFirefoxMenuOverride(
    content::BrowserContext* context,
    content::RenderFrameHost& frame,
    const content::ContextMenuParams& params);

// Whether `params`, of a click on an item of `extension`, are of a menu for a
// tab or a bookmark that the extension opened itself. Such a click grants no
// activeTab, since the add-on chose the tab, not the user.
bool IsOwnFirefoxMenuOverrideClick(const Extension* extension,
                                   const content::ContextMenuParams& params);

// The viewType of a click in a menu for a tab or a bookmark; empty for a
// click in another menu.
std::string FirefoxMenuOverrideClickViewType(
    const content::ContextMenuParams& params);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_FIREFOX_MENU_OVERRIDE_H_
