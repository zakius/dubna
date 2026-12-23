// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/firefox_menu_override.h"

#include "base/functional/bind.h"
#include "base/strings/string_number_conversions.h"
#include "chrome/browser/extensions/context_menu_matcher.h"
#include "chrome/browser/extensions/extension_tab_util.h"
#include "chrome/browser/extensions/firefox_bookmark_menus.h"
#include "chrome/browser/extensions/firefox_tab_menus.h"
#include "chrome/browser/extensions/menu_manager.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/context_menu_params.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/browser/extension_util.h"
#include "extensions/common/constants.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/url_pattern_set.h"
#include "url/origin.h"

namespace extensions {

namespace {

using Kind = blink::mojom::FirefoxMenuOverrideKind;

// Where a click's ContextMenuParams carry the add-on that opened the menu
// and the view that it opened in, in their properties for the embedder.
constexpr char kExtensionIdProperty[] = "firefox_override_extension_id";
constexpr char kViewTypeProperty[] = "firefox_override_view_type";

// The Firefox add-on whose page `frame` holds, or null.
const Extension* GetFirefoxAddOn(content::BrowserContext* context,
                                 content::RenderFrameHost& frame) {
  const url::Origin& origin = frame.GetLastCommittedOrigin();
  if (origin.scheme() != kExtensionScheme) {
    return nullptr;
  }
  const Extension* extension =
      ExtensionRegistry::Get(context)->enabled_extensions().GetByID(
          origin.host());
  return extension && IsFirefoxAddOn(*extension) ? extension : nullptr;
}

content::WebContents* GetTab(content::BrowserContext* context,
                             const ExtensionId& extension_id,
                             const std::string& id) {
  int tab_id = -1;
  content::WebContents* tab = nullptr;
  if (!base::StringToInt(id, &tab_id) ||
      !ExtensionTabUtil::GetTabById(
          tab_id, context, util::IsIncognitoEnabled(extension_id, context),
          &tab)) {
    return nullptr;
  }
  return tab;
}

std::string GetProperty(const content::ContextMenuParams& params,
                        const char* name) {
  auto it = params.properties.find(name);
  return it == params.properties.end() ? std::string() : it->second;
}

}  // namespace

FirefoxMenuOverride::FirefoxMenuOverride(Kind kind,
                                         const ExtensionId& extension_id,
                                         const GURL& view_url)
    : kind(kind), extension_id(extension_id), view_url(view_url) {}

FirefoxMenuOverride::~FirefoxMenuOverride() = default;

bool FirefoxMenuOverride::HasOwnContext() const {
  return kind == Kind::kTab || kind == Kind::kBookmark;
}

bool FirefoxMenuOverride::Shows(content::BrowserContext* context,
                                const MenuItem* item) const {
  if (kind == Kind::kBookmark) {
    if (!IsFirefoxBookmarkItem(context, item)) {
      return false;
    }
  } else if (!item->contexts().Contains(MenuItem::TAB)) {
    return false;
  }
  // A private tab's items are those of the add-ons that may run there.
  if (tab && tab->GetBrowserContext()->IsOffTheRecord() &&
      !util::IsIncognitoEnabled(item->extension_id(), context)) {
    return false;
  }
  if (!item->firefox_add_on()) {
    return true;
  }
  const URLPatternSet& patterns = item->document_url_patterns();
  if (!item->firefox_view_types().empty()) {
    if (!patterns.is_empty() && !patterns.MatchesURL(view_url)) {
      return false;
    }
  } else if (kind == Kind::kTab && !patterns.is_empty() &&
             !patterns.MatchesURL(tab_url)) {
    return false;
  }
  // A tab has no link or medium for targetUrlPatterns to match. Firefox
  // doesn't read them, nor other documentUrlPatterns, for a bookmark.
  return kind == Kind::kBookmark || item->firefox_target_url_patterns().empty();
}

std::unique_ptr<FirefoxMenuOverride> GetFirefoxMenuOverride(
    content::BrowserContext* context,
    content::RenderFrameHost& frame,
    const content::ContextMenuParams& params) {
  if (params.firefox_menu_override == Kind::kNone) {
    return nullptr;
  }
  // The renderer has checked the add-on's permissions. The menu shows no more
  // than the tab's or bookmark's own menu, so they aren't checked again.
  const Extension* extension = GetFirefoxAddOn(context, frame);
  if (!extension) {
    return nullptr;
  }
  auto menu_override = std::make_unique<FirefoxMenuOverride>(
      params.firefox_menu_override, extension->id(),
      params.is_subframe ? params.frame_url : params.page_url);
  if (menu_override->kind == Kind::kBookmark) {
    menu_override->bookmark_id = params.firefox_menu_override_id;
  } else if (menu_override->kind == Kind::kTab) {
    content::WebContents* tab =
        GetTab(context, extension->id(), params.firefox_menu_override_id);
    if (tab) {
      menu_override->tab = tab->GetWeakPtr();
      menu_override->tab_url = tab->GetLastCommittedURL();
    } else {
      menu_override->is_tab_missing = true;
    }
  }
  return menu_override;
}

bool IsOwnFirefoxMenuOverrideClick(const Extension* extension,
                                   const content::ContextMenuParams& params) {
  return extension &&
         GetProperty(params, kExtensionIdProperty) == extension->id();
}

std::string FirefoxMenuOverrideClickViewType(
    const content::ContextMenuParams& params) {
  return GetProperty(params, kViewTypeProperty);
}

void ContextMenuMatcher::SetFirefoxOverride(
    content::RenderFrameHost& frame,
    const content::ContextMenuParams& params) {
  firefox_override_ = GetFirefoxMenuOverride(browser_context_, frame, params);
  if (firefox_override_ && firefox_override_->HasOwnContext()) {
    filter_ = base::BindRepeating(&FirefoxMenuOverride::Shows,
                                  base::Unretained(firefox_override_.get()),
                                  base::Unretained(browser_context_.get()));
    // The text selected in the add-on's page isn't the tab's or bookmark's.
    firefox_selection_text_.clear();
  }
}

bool ContextMenuMatcher::FirefoxOverrideFillsMenu() const {
  return firefox_override_ && !firefox_override_->is_tab_missing &&
         firefox_override_->kind != Kind::kItemsAndDefaults;
}

bool ContextMenuMatcher::AppendFirefoxOverrideMenu() {
  if (!FirefoxOverrideFillsMenu()) {
    return false;
  }
  int index = 0;
  for (const MenuItem::ExtensionKey& key :
       FirefoxTabMenuExtensions(browser_context_)) {
    AppendExtensionItems(key, std::u16string(), &index,
                         /*is_action_menu=*/false);
  }
  // The add-on's own items, before these.
  FirefoxItemsAppended(/*start=*/0, std::u16string(),
                       /*is_action_menu=*/false);
  return true;
}

bool ContextMenuMatcher::FirefoxOverrideLeavesOut(
    const MenuItem::ExtensionKey& key) const {
  return firefox_override_ &&
         (firefox_override_->is_tab_missing ||
          firefox_override_->kind == Kind::kItems ||
          firefox_override_->extension_id == key.extension_id);
}

bool ContextMenuMatcher::ExecuteFirefoxOverrideCommand(const MenuItem& item,
                                                       int event_flags) {
  if (!firefox_override_ || !firefox_override_->HasOwnContext()) {
    return false;
  }
  content::WebContents* tab = firefox_override_->tab.get();
  if (firefox_override_->kind == Kind::kTab && !tab) {
    return true;
  }
  content::ContextMenuParams params;
  if (firefox_override_->kind == Kind::kBookmark) {
    SetFirefoxBookmarkClickId(firefox_override_->bookmark_id, params);
  }
  params.page_url = firefox_override_->tab_url;
  params.frame_url = firefox_override_->view_url;
  params.properties[kExtensionIdProperty] = firefox_override_->extension_id;
  params.properties[kViewTypeProperty] = firefox_view_type_;
  MenuManager::Get(browser_context_)
      ->ExecuteCommand(browser_context_, tab, /*render_frame_host=*/nullptr,
                       params, item.id(), event_flags);
  return true;
}

}  // namespace extensions
