// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/firefox_menu_events.h"

#include <algorithm>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string_view>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/values.h"
#include "chrome/browser/extensions/context_menu_matcher.h"
#include "chrome/browser/extensions/extension_tab_util.h"
#include "chrome/browser/extensions/firefox_menu_access_keys.h"
#include "chrome/browser/extensions/firefox_menu_override.h"
#include "chrome/browser/extensions/firefox_menu_view_types.h"
#include "chrome/browser/extensions/firefox_tab_menus.h"
#include "chrome/browser/extensions/menu_manager.h"
#include "chrome/common/extensions/api/context_menus.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/context_menu_params.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "extensions/browser/event_router.h"
#include "extensions/browser/extension_action.h"
#include "extensions/browser/extension_action_manager.h"
#include "extensions/browser/extension_api_frame_id_map.h"
#include "extensions/browser/extension_event_histogram_value.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/browser/extension_util.h"
#include "extensions/browser/extensions_browser_client.h"
#include "extensions/browser/view_type_utils.h"
#include "extensions/common/api/extension_action/action_info.h"
#include "extensions/common/event_args.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/firefox_menus_permission.h"
#include "extensions/common/mojom/context_type.mojom.h"
#include "extensions/common/mojom/view_type.mojom.h"
#include "extensions/common/permissions/permissions_data.h"
#include "third_party/blink/public/mojom/context_menu/context_menu.mojom-shared.h"
#include "third_party/blink/public/mojom/forms/form_control_type.mojom-shared.h"
#include "ui/base/models/image_model.h"
#include "ui/base/models/menu_model_delegate.h"
#include "ui/menus/simple_menu_model.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace extensions {

namespace {

using ItemMap = std::map<int, MenuItem::Id>;
using MediaType = blink::mojom::ContextMenuDataMediaType;

// The open menu, as Firefox's gMenuBuilder has one.
FirefoxMenuState* g_open_menu = nullptr;

void Dispatch(content::BrowserContext* context,
              const ExtensionId& extension_id,
              std::string_view event_name,
              base::ListValue args) {
  EventRouter* router = EventRouter::Get(context);
  if (!router) {
    return;
  }
  router->DispatchEventToExtension(
      extension_id, std::make_unique<Event>(
                        events::FOR_TEST, event_name,
                        base::MakeRefCounted<EventArgs>(std::move(args))));
}

// The onHidden events that wait for a click, by add-on (FirefoxMenuClick).
std::map<ExtensionId, std::vector<base::OnceClosure>>& WaitingOnHidden() {
  static base::NoDestructor<
      std::map<ExtensionId, std::vector<base::OnceClosure>>>
      waiting;
  return *waiting;
}

void SendOnHidden(base::WeakPtr<content::BrowserContext> context,
                  const ExtensionId& extension_id) {
  // A menu destroyed with its profile has no one to tell.
  ExtensionsBrowserClient* client = ExtensionsBrowserClient::Get();
  if (!context || !client || !client->IsValidContext(context.get())) {
    return;
  }
  Dispatch(context.get(), extension_id,
           api::context_menus::OnHidden::kEventName, base::ListValue());
}

// Firefox's canAccessContext(): a menu in a private window is only for the
// add-ons that may run there.
bool CanAccess(const Extension& extension, content::BrowserContext* context) {
  return IsFirefoxAddOn(extension) &&
         (!context->IsOffTheRecord() ||
          util::IsIncognitoEnabled(extension.id(), context));
}

// The Firefox add-ons that get onShown in a page's or a tab's menu: those
// that listen to it, also in an event page that has stopped, which it wakes.
std::vector<const Extension*> OnShownListeners(
    content::BrowserContext* context) {
  std::vector<const Extension*> listeners;
  EventRouter* router = EventRouter::Get(context);
  if (!router) {
    return listeners;
  }
  for (const auto& extension :
       ExtensionRegistry::Get(context)->enabled_extensions()) {
    if (CanAccess(*extension, context) &&
        router->ExtensionHasEventListener(
            extension->id(), api::context_menus::OnShown::kEventName)) {
      listeners.push_back(extension.get());
    }
  }
  return listeners;
}

// Firefox gives onShown the menu's URLs and text only for a page that the
// add-on may access: with its host permissions, activeTab on `tab`, or its
// own page.
bool CanSeePage(const Extension& extension,
                const GURL& url,
                content::WebContents* tab) {
  if (url::Origin::Create(url).IsSameOriginWith(extension.origin())) {
    return true;
  }
  int tab_id = tab ? ExtensionTabUtil::GetTabId(tab) : -1;
  return extension.permissions_data()->GetPageAccess(url, tab_id, nullptr) ==
         PermissionsData::PageAccess::kAllowed;
}

bool IsTab(content::WebContents* web_contents) {
  return GetViewType(web_contents) == mojom::ViewType::kTabContents;
}

// A link, also one whose URL isn't valid (href="http://"), which Firefox
// calls a link (firefox_menu_items.h).
bool OnLink(const content::ContextMenuParams& params) {
  return !params.unfiltered_link_url.is_empty() ||
         !params.invalid_link_url.empty();
}

std::string LinkUrl(const content::ContextMenuParams& params) {
  if (!params.unfiltered_link_url.is_empty()) {
    return params.unfiltered_link_url.spec();
  }
  return params.invalid_link_url;
}

// A link without text, such as one around an image, has its URL as its
// text in Firefox.
std::u16string LinkText(const content::ContextMenuParams& params) {
  if (base::TrimWhitespace(params.link_text, base::TRIM_ALL).empty()) {
    return base::UTF8ToUTF16(LinkUrl(params));
  }
  return params.link_text;
}

// The text selected in the frame, as onClicked gives it
// (AddFirefoxClickData()).
std::u16string SelectionText(const content::ContextMenuParams& params) {
  if (!params.firefox_selection_text.empty()) {
    return params.firefox_selection_text;
  }
  return params.selection_text;
}

// Firefox's getMenuContexts() for a page's menu, in its order.
base::ListValue PageContexts(const content::ContextMenuParams& params) {
  base::ListValue contexts;
  if (params.media_type == MediaType::kAudio) {
    contexts.Append("audio");
  }
  if (params.is_editable) {
    contexts.Append("editable");
  }
  if (params.is_subframe) {
    contexts.Append("frame");
  }
  if (params.media_type == MediaType::kImage) {
    contexts.Append("image");
  }
  if (OnLink(params)) {
    contexts.Append("link");
  }
  if (params.form_control_type ==
      blink::mojom::FormControlType::kInputPassword) {
    contexts.Append("password");
  }
  if (!SelectionText(params).empty()) {
    contexts.Append("selection");
  }
  if (params.media_type == MediaType::kVideo) {
    contexts.Append("video");
  }
  if (contexts.empty()) {
    contexts.Append("page");
  }
  contexts.Append("all");
  return contexts;
}

// Firefox's addMenuEventInfo() for a page's menu.
base::DictValue PageMenuInfo(const Extension& extension,
                             content::WebContents* web_contents,
                             content::RenderFrameHost* frame,
                             const content::ContextMenuParams& params) {
  base::DictValue info;
  info.Set("contexts", PageContexts(params));
  if (const char* view_type = FirefoxMenuViewType(web_contents)) {
    info.Set("viewType", view_type);
  }
  bool on_media = true;
  switch (params.media_type) {
    case MediaType::kImage:
      info.Set("mediaType", "image");
      break;
    case MediaType::kVideo:
      info.Set("mediaType", "video");
      break;
    case MediaType::kAudio:
      info.Set("mediaType", "audio");
      break;
    default:
      on_media = false;
  }
  if (frame) {
    int frame_id = ExtensionApiFrameIdMap::GetFrameId(frame);
    if (frame_id != ExtensionApiFrameIdMap::kInvalidFrameId) {
      info.Set("frameId", frame_id);
    }
  }
  info.Set("editable", params.is_editable);

  const GURL& url = params.is_subframe ? params.frame_url : params.page_url;
  if (!CanSeePage(extension, url,
                  IsTab(web_contents) ? web_contents : nullptr)) {
    return info;
  }
  if (OnLink(params)) {
    info.Set("linkText", LinkText(params));
    info.Set("linkUrl", LinkUrl(params));
  }
  if (on_media) {
    info.Set("srcUrl", params.src_url.spec());
  }
  info.Set("pageUrl", params.page_url.spec());
  if (params.is_subframe) {
    info.Set("frameUrl", params.frame_url.spec());
  }
  std::u16string selection = SelectionText(params);
  if (!selection.empty()) {
    info.Set("selectionText", selection);
  }
  // The element's ID for menus.getTargetElement, with Firefox's menus
  // permission only (firefox_menus_permission.h).
  if (params.firefox_target_element_id &&
      HasFirefoxMenusPermission(extension)) {
    info.Set("targetElementId", params.firefox_target_element_id);
  }
  return info;
}

// onShown's info in a menu of a tab, of an add-on's toolbar button, of a
// bookmark or in the Tools menu, whose only context is the menu's: the tab's
// page URL with the add-on's access.
base::DictValue BrowserMenuInfo(const Extension& extension,
                                std::string_view context,
                                content::WebContents* tab) {
  base::DictValue info;
  base::ListValue contexts;
  contexts.Append(context);
  // Firefox's "all" is the contexts of a page, and an action's.
  if (context != "tab" && context != "bookmark" && context != "tools_menu") {
    contexts.Append("all");
  }
  info.Set("contexts", std::move(contexts));
  info.Set("editable", false);
  if (tab && CanSeePage(extension, tab->GetLastCommittedURL(), tab)) {
    info.Set("pageUrl", tab->GetLastCommittedURL().spec());
  }
  return info;
}

// The context of the menu of `extension`'s toolbar button, or of its page
// action's button (FirefoxMenuAction()).
const char* ActionContext(const Extension& extension,
                          content::BrowserContext* context) {
  ExtensionAction* action = FirefoxMenuAction(
      ExtensionActionManager::Get(context)->GetExtensionAction(extension));
  if (action && action->action_type() == ActionInfo::Type::kPage) {
    return "page_action";
  }
  return extension.manifest_version() >= 3 ? "action" : "browser_action";
}

// Whether the menu shows the item `id`: it and its parents are visible.
bool IsShown(const MenuManager& manager, const MenuItem::Id& id) {
  const MenuItem* item = manager.GetItemById(id);
  while (item) {
    if (!item->visible()) {
      return false;
    }
    if (!item->parent_id()) {
      return true;
    }
    item = manager.GetItemById(*item->parent_id());
  }
  return false;
}

// onShown's menuIds: the IDs of the add-on's items that the menu shows,
// parents before their children, as Firefox lists them.
base::ListValue ShownMenuIds(const ItemMap& items,
                             const MenuManager& manager,
                             const ExtensionId& extension_id) {
  base::ListValue ids;
  for (const auto& [command_id, id] : items) {
    if (id.extension_key.extension_id != extension_id ||
        !IsShown(manager, id)) {
      continue;
    }
    if (id.uid == 0) {
      ids.Append(id.string_uid);
    } else {
      ids.Append(id.uid);
    }
  }
  return ids;
}

void SendOnShown(FirefoxMenuState& state,
                 const Extension& extension,
                 base::DictValue info,
                 const ItemMap& items,
                 content::WebContents* tab) {
  MenuManager* manager = MenuManager::Get(state.browser_context);
  if (!manager) {
    return;
  }
  info.Set("menuIds", ShownMenuIds(items, *manager, extension.id()));
  base::ListValue args;
  args.Append(std::move(info));
  // Without a tab, the renderer gives the listener undefined for it, as
  // Firefox does (firefox_menu_shown_tab.h).
  if (tab) {
    ExtensionTabUtil::ScrubTabBehavior scrub_tab_behavior =
        ExtensionTabUtil::GetScrubTabBehavior(
            &extension, mojom::ContextType::kPrivilegedExtension, tab);
    args.Append(
        ExtensionTabUtil::CreateTabObject(tab, scrub_tab_behavior, &extension)
            .ToValue());
  }
  state.shown_to.insert(extension.id());
  Dispatch(state.browser_context, extension.id(),
           api::context_menus::OnShown::kEventName, std::move(args));
}

// onHidden also goes to the Firefox add-ons whose items the menu showed,
// without an onShown listener too, as in Firefox.
void AddAddOnsOfShownItems(FirefoxMenuState& state, const ItemMap& items) {
  MenuManager* manager = MenuManager::Get(state.browser_context);
  if (!manager) {
    return;
  }
  for (const auto& [command_id, id] : items) {
    const Extension* extension = ExtensionRegistry::Get(state.browser_context)
                                     ->enabled_extensions()
                                     .GetByID(id.extension_key.extension_id);
    if (extension && CanAccess(*extension, state.browser_context) &&
        IsShown(*manager, id)) {
      state.shown_to.insert(extension->id());
    }
  }
}

// The add-on whose item, or whose submenu of items, is the menu's entry at
// `index`; empty for a separator or another entry.
ExtensionId EntryExtensionId(const ui::MenuModel& model,
                             size_t index,
                             const ItemMap& items) {
  int command_id = model.GetCommandIdAt(index);
  auto it = items.find(command_id);
  if (it != items.end()) {
    return it->second.extension_key.extension_id;
  }
  const ui::MenuModel* submenu = model.GetSubmenuModelAt(index);
  if (!submenu ||
      !ContextMenuMatcher::IsExtensionsCustomCommandId(command_id)) {
    return ExtensionId();
  }
  for (size_t i = 0; i < submenu->GetItemCount(); ++i) {
    ExtensionId extension_id = EntryExtensionId(*submenu, i, items);
    if (!extension_id.empty()) {
      return extension_id;
    }
  }
  return ExtensionId();
}

// The number of items `items` have, their children's too.
int CountItems(const MenuItem::OwnedList& items) {
  int count = static_cast<int>(items.size());
  for (const auto& item : items) {
    count += CountItems(item->children());
  }
  return count;
}

// The indexes, from ContextMenuMatcher::ConvertToExtensionsCustomCommandId(0),
// of the command IDs that the extension items in `model` have.
std::set<int> UsedExtensionIndexes(const ui::MenuModel& model,
                                   const ItemMap& items) {
  int first = ContextMenuMatcher::ConvertToExtensionsCustomCommandId(0);
  std::set<int> used;
  for (const auto& [command_id, id] : items) {
    used.insert(command_id - first);
  }
  // An add-on's submenu has no item of its own.
  for (size_t i = 0; i < model.GetItemCount(); ++i) {
    int command_id = model.GetCommandIdAt(i);
    if (ContextMenuMatcher::IsExtensionsCustomCommandId(command_id)) {
      used.insert(command_id - first);
    }
  }
  return used;
}

// The lowest index from 1 with `count` free indexes from it. Not 0: at 0,
// AppendExtensionItems() adds the separator before the first extension item,
// which the menu still has.
int FreeExtensionIndex(const std::set<int>& used, int count) {
  int index = 1;
  for (int used_index : used) {
    if (used_index >= index + count) {
      break;
    }
    index = std::max(index, used_index + 1);
  }
  return index;
}

// Firefox's access keys (firefox_menu_access_keys.h), in the menu and in
// the extension items' submenus, each a menu of its own.
void AssignAccessKeys(
    ui::SimpleMenuModel& model,
    const std::vector<std::unique_ptr<ui::SimpleMenuModel>>& submenus,
    const ItemMap& items,
    content::BrowserContext* context) {
  MenuManager* menu_manager = MenuManager::Get(context);
  if (!menu_manager) {
    return;
  }
  AssignFirefoxAccessKeys(model, items, *menu_manager);
  for (const auto& submenu : submenus) {
    AssignFirefoxAccessKeys(*submenu, items, *menu_manager);
  }
}

// Moves the entry at `from` to `to`, before it, with what the extension
// items have: their type, label, radio group, submenu and icon.
void MoveEntry(ui::SimpleMenuModel& model, size_t from, size_t to) {
  int command_id = model.GetCommandIdAt(from);
  std::u16string label = model.GetLabelAt(from);
  switch (model.GetTypeAt(from)) {
    case ui::MenuModel::TYPE_SEPARATOR:
      model.InsertSeparatorAt(to, model.GetSeparatorTypeAt(from));
      break;
    case ui::MenuModel::TYPE_CHECK:
      model.InsertCheckItemAt(to, command_id, label);
      break;
    case ui::MenuModel::TYPE_RADIO:
      model.InsertRadioItemAt(to, command_id, label, model.GetGroupIdAt(from));
      break;
    case ui::MenuModel::TYPE_SUBMENU:
      model.InsertSubMenuAt(to, command_id, label,
                            model.GetSubmenuModelAt(from));
      break;
    default:
      model.InsertItemAt(to, command_id, label);
  }
  // The entry is now one further.
  ui::ImageModel icon = model.GetIconAt(from + 1);
  if (!icon.IsEmpty()) {
    model.SetIcon(to, icon);
  }
  model.RemoveItemAt(from + 1);
}

}  // namespace

FirefoxMenuState::FirefoxMenuState(ContextMenuMatcher& matcher)
    : matcher(&matcher) {}

FirefoxMenuState::~FirefoxMenuState() {
  Close();
}

void FirefoxMenuState::Open(content::BrowserContext* context) {
  // A menu shown again: its last showing ends.
  Close();
  open = true;
  browser_context = context;
  g_open_menu = this;
}

void FirefoxMenuState::Close() {
  if (!open) {
    return;
  }
  open = false;
  if (g_open_menu == this) {
    g_open_menu = nullptr;
  }
  std::set<ExtensionId> to = std::move(shown_to);
  shown_to.clear();
  // A menu destroyed after its profile has no one to tell.
  ExtensionsBrowserClient* client = ExtensionsBrowserClient::Get();
  if (!client || !client->IsValidContext(browser_context)) {
    return;
  }
  for (const ExtensionId& extension_id : to) {
    base::OnceClosure send = base::BindOnce(
        &SendOnHidden, browser_context->GetWeakPtr(), extension_id);
    auto waiting = WaitingOnHidden().find(extension_id);
    if (waiting != WaitingOnHidden().end()) {
      waiting->second.push_back(std::move(send));
    } else {
      std::move(send).Run();
    }
  }
}

// static
std::unique_ptr<FirefoxMenuClick> FirefoxMenuClick::MaybeCreate(
    const Extension& extension) {
  return IsFirefoxAddOn(extension)
             ? std::make_unique<FirefoxMenuClick>(extension.id())
             : nullptr;
}

FirefoxMenuClick::FirefoxMenuClick(const ExtensionId& extension_id)
    : extension_id_(extension_id) {
  WaitingOnHidden().try_emplace(extension_id_);
}

FirefoxMenuClick::~FirefoxMenuClick() {
  // Empty when another click of the add-on took them.
  auto waiting = WaitingOnHidden().extract(extension_id_);
  if (waiting) {
    for (base::OnceClosure& send : waiting.mapped()) {
      std::move(send).Run();
    }
  }
}

void RefreshFirefoxMenu(content::BrowserContext* context,
                        const ExtensionId& extension_id) {
  if (!g_open_menu || !ExtensionsBrowserClient::Get()->IsSameContext(
                          context, g_open_menu->browser_context)) {
    return;
  }
  g_open_menu->matcher->FirefoxRefresh(extension_id);
}

void ContextMenuMatcher::FirefoxItemsAppended(
    size_t start,
    const std::u16string& selection_text,
    bool is_action_menu) {
  if (!firefox_menu_) {
    firefox_menu_ = std::make_unique<FirefoxMenuState>(*this);
  }
  FirefoxMenuState& state = *firefox_menu_;
  state.start = start;
  state.end = menu_model_->GetItemCount();
  state.selection_text = selection_text;
  state.is_action_menu = is_action_menu;

  // A Firefox add-on's action menu starts with its items and the separator
  // after them (AppendFirefoxActionItems()), where Chromium's starts with the
  // add-on's name and a separator, which follow.
  MenuItem* item = nullptr;
  if (is_action_menu && !extension_item_map_.empty()) {
    item = GetExtensionMenuItem(extension_item_map_.begin()->first);
  }
  if (item && item->firefox_add_on()) {
    size_t from = start;
    while (from < state.end &&
           menu_model_->GetTypeAt(from) == ui::MenuModel::TYPE_SEPARATOR) {
      ++from;
    }
    for (size_t i = 0; from + i < state.end; ++i) {
      MoveEntry(*menu_model_, from + i, i);
    }
    state.start = 0;
    state.end -= from;
  }
  if (firefox_override_) {
    PlaceFirefoxOverrideItems();
  }
  AssignAccessKeys(*menu_model_, extension_menu_models_, extension_item_map_,
                   browser_context_);
}

void ContextMenuMatcher::FirefoxPageMenuShown(
    content::WebContents* web_contents,
    content::RenderFrameHost* frame,
    const content::ContextMenuParams& params) {
  // A menu that takes no extension items (FirefoxItemsAppended() never ran:
  // a <webview>'s, an app's) gets no events and no refresh(), as Chromium
  // keeps extension items out of it.
  if (!firefox_menu_) {
    return;
  }
  FirefoxMenuState& state = *firefox_menu_;
  if (firefox_override_ && firefox_override_->is_tab_missing) {
    return;
  }
  state.Open(browser_context_);
  if (firefox_override_ && firefox_override_->HasOwnContext()) {
    SendFirefoxOverrideShown();
    return;
  }
  // The tab argument, which a page in an add-on's popup or side panel
  // doesn't have.
  content::WebContents* tab = IsTab(web_contents) ? web_contents : nullptr;
  for (const Extension* extension : OnShownListeners(browser_context_)) {
    SendOnShown(state, *extension,
                PageMenuInfo(*extension, web_contents, frame, params),
                extension_item_map_, tab);
  }
  AddAddOnsOfShownItems(state, extension_item_map_);
}

void ContextMenuMatcher::FirefoxActionMenuShown(
    const Extension& extension,
    content::WebContents* active_tab) {
  // As in FirefoxPageMenuShown().
  if (!firefox_menu_) {
    return;
  }
  FirefoxMenuState& state = *firefox_menu_;
  state.action_extension_id = extension.id();
  // A Firefox add-on's menu that opens without its items gets those of
  // refresh() at its top too.
  if (IsFirefoxAddOn(extension) && extension_item_map_.empty()) {
    state.start = 0;
    state.end = 0;
  }
  state.Open(browser_context_);
  if (!CanAccess(extension, browser_context_)) {
    return;
  }
  SendOnShown(
      state, extension,
      BrowserMenuInfo(extension, ActionContext(extension, browser_context_),
                      active_tab),
      extension_item_map_, active_tab);
}

void ContextMenuMatcher::FirefoxTabMenuShown(content::WebContents* tab) {
  // As in FirefoxPageMenuShown().
  if (!firefox_menu_) {
    return;
  }
  FirefoxMenuState& state = *firefox_menu_;
  state.Open(browser_context_);
  for (const Extension* extension : OnShownListeners(browser_context_)) {
    SendOnShown(state, *extension, BrowserMenuInfo(*extension, "tab", tab),
                extension_item_map_, tab);
  }
  AddAddOnsOfShownItems(state, extension_item_map_);
}

void ContextMenuMatcher::FirefoxBookmarkMenuShown(
    const std::string& bookmark_id) {
  // As in FirefoxPageMenuShown().
  if (!firefox_menu_) {
    return;
  }
  FirefoxMenuState& state = *firefox_menu_;
  state.Open(browser_context_);
  // A bookmark's menu has no tab (firefox_bookmark_menus.h).
  for (const Extension* extension : OnShownListeners(browser_context_)) {
    base::DictValue info =
        BrowserMenuInfo(*extension, "bookmark", /*tab=*/nullptr);
    info.Set("bookmarkId", bookmark_id);
    SendOnShown(state, *extension, std::move(info), extension_item_map_,
                /*tab=*/nullptr);
  }
  AddAddOnsOfShownItems(state, extension_item_map_);
}

void ContextMenuMatcher::FirefoxToolsMenuShown(
    content::WebContents* active_tab) {
  // As in FirefoxPageMenuShown().
  if (!firefox_menu_) {
    return;
  }
  FirefoxMenuState& state = *firefox_menu_;
  state.Open(browser_context_);
  for (const Extension* extension : OnShownListeners(browser_context_)) {
    SendOnShown(state, *extension,
                BrowserMenuInfo(*extension, "tools_menu", active_tab),
                extension_item_map_, active_tab);
  }
  AddAddOnsOfShownItems(state, extension_item_map_);
}

void ContextMenuMatcher::SendFirefoxOverrideShown() {
  const FirefoxMenuOverride& menu_override = *firefox_override_;
  content::WebContents* tab = menu_override.tab.get();
  for (const Extension* extension : OnShownListeners(browser_context_)) {
    // A private tab in the sidebar of a normal window.
    if (tab && !CanAccess(*extension, tab->GetBrowserContext())) {
      continue;
    }
    base::DictValue info =
        BrowserMenuInfo(*extension, tab ? "tab" : "bookmark", tab);
    if (!menu_override.bookmark_id.empty()) {
      info.Set("bookmarkId", menu_override.bookmark_id);
    }
    if (!firefox_view_type_.empty()) {
      info.Set("viewType", firefox_view_type_);
    }
    info.Set("frameUrl", menu_override.view_url.spec());
    SendOnShown(*firefox_menu_, *extension, std::move(info),
                extension_item_map_, tab);
  }
  AddAddOnsOfShownItems(*firefox_menu_, extension_item_map_);
}

content::ContextMenuParams ContextMenuMatcher::FirefoxClickParams(
    const MenuItem& item,
    content::WebContents* web_contents,
    const content::ContextMenuParams& params) const {
  content::ContextMenuParams result = params;
  // Firefox's action menu has the active tab's URL as its pageUrl
  // (actionContextMenu()); Chromium's has none.
  if (firefox_menu_ && firefox_menu_->is_action_menu && item.firefox_add_on() &&
      web_contents) {
    result.page_url = web_contents->GetLastCommittedURL();
  }
  return result;
}

void ContextMenuMatcher::FirefoxMenuHidden() {
  if (firefox_menu_) {
    firefox_menu_->Close();
  }
}

void ContextMenuMatcher::FirefoxRefresh(const ExtensionId& extension_id) {
  FirefoxMenuState& state = *firefox_menu_;
  if (state.is_action_menu && extension_id != state.action_extension_id) {
    return;
  }
  if (firefox_override_ && firefox_override_->extension_id == extension_id) {
    PlaceFirefoxOverrideItems();
    if (firefox_override_->item_count) {
      state.shown_to.insert(extension_id);
    }
    FirefoxItemsChanged();
    return;
  }
  // Items after the extension items may have gone since.
  size_t end = std::min(state.end, menu_model_->GetItemCount());
  size_t start = std::min(state.start, end);

  // The add-on's entries go, and its new ones take the place of the first,
  // or come after the other add-ons'. The submenus of the old ones stay
  // until the matcher goes: the open menu's views may still have them.
  int index = 0;
  std::optional<size_t> first;
  if (state.is_action_menu) {
    // All of an action menu's extension items, and the separators around
    // them, are its add-on's.
    while (end > start) {
      menu_model_->RemoveItemAt(--end);
    }
    extension_item_map_.clear();
    first = start;
  } else {
    for (size_t i = end; i > start; --i) {
      if (EntryExtensionId(*menu_model_, i - 1, extension_item_map_) ==
          extension_id) {
        menu_model_->RemoveItemAt(i - 1);
        --end;
        first = i - 1;
      }
    }
    std::erase_if(extension_item_map_, [&extension_id](const auto& entry) {
      return entry.second.extension_key.extension_id == extension_id;
    });
    // The lowest free IDs, the add-on's old ones among them, enough for all
    // its items and its submenu. IDs above the other add-ons' would climb
    // when add-ons refresh in turn, and past the menu's range of extension
    // command IDs, AppendExtensionItems() appends nothing.
    const MenuItem::OwnedList* items =
        MenuManager::Get(browser_context_)
            ->MenuItems(MenuItem::ExtensionKey(extension_id));
    index = FreeExtensionIndex(
        UsedExtensionIndexes(*menu_model_, extension_item_map_),
        (items ? CountItems(*items) : 0) + 1);
  }

  // AppendExtensionItems() appends to the model's end, from where they move.
  size_t appended_from = menu_model_->GetItemCount();
  AppendExtensionItems(MenuItem::ExtensionKey(extension_id),
                       state.selection_text, &index, state.is_action_menu);
  size_t appended = menu_model_->GetItemCount() - appended_from;
  size_t at = first.value_or(end);
  for (size_t i = 0; i < appended; ++i) {
    if (at + i != appended_from + i) {
      MoveEntry(*menu_model_, appended_from + i, at + i);
    }
  }
  state.start = start;
  state.end = end + appended;
  // Its items show now, so onHidden goes to it too, as in Firefox.
  if (appended) {
    state.shown_to.insert(extension_id);
  }
  if (firefox_override_) {
    SeparateFirefoxOverrideItems();
  }
  FirefoxItemsChanged();
}

void ContextMenuMatcher::FirefoxItemsChanged() {
  AssignAccessKeys(*menu_model_, extension_menu_models_, extension_item_map_,
                   browser_context_);
  if (ui::MenuModelDelegate* delegate = menu_model_->menu_model_delegate()) {
    delegate->OnMenuStructureChanged();
  }
}

void ContextMenuMatcher::PlaceFirefoxOverrideItems() {
  FirefoxMenuState& state = *firefox_menu_;
  FirefoxMenuOverride& menu_override = *firefox_override_;
  // At a refresh(), the ones that the menu has go first, and the separator
  // after them.
  menu_override.shows_items = false;
  SeparateFirefoxOverrideItems();
  for (size_t i = 0; i < menu_override.item_count; ++i) {
    menu_model_->RemoveItemAt(0);
  }
  state.start -= menu_override.item_count;
  state.end -= menu_override.item_count;
  menu_override.item_count = 0;
  std::erase_if(extension_item_map_, [&menu_override](const auto& entry) {
    return entry.second.extension_key.extension_id ==
           menu_override.extension_id;
  });
  if (menu_override.is_tab_missing) {
    return;
  }

  MenuItem::ExtensionKey key(menu_override.extension_id);
  const Extension* extension = nullptr;
  bool can_cross_incognito = false;
  MenuItem::List items;
  if (!GetRelevantExtensionTopLevelItems(key, extension, can_cross_incognito,
                                         &items)) {
    return;
  }
  // Appended to the model's end, from where they move, as in
  // FirefoxRefresh().
  int index = FreeExtensionIndex(
      UsedExtensionIndexes(*menu_model_, extension_item_map_),
      CountItems(*MenuManager::Get(browser_context_)->MenuItems(key)));
  size_t appended_from = menu_model_->GetItemCount();
  RecursivelyAppendExtensionItems(items, can_cross_incognito,
                                  state.selection_text, menu_model_, &index,
                                  /*is_action_menu_top_level=*/false);
  menu_override.item_count = menu_model_->GetItemCount() - appended_from;
  if (appended_from) {
    for (size_t i = 0; i < menu_override.item_count; ++i) {
      MoveEntry(*menu_model_, appended_from + i, i);
    }
  }
  state.start += menu_override.item_count;
  state.end += menu_override.item_count;
  menu_override.shows_items = std::ranges::any_of(
      items, [](const MenuItem* item) { return item->visible(); });
  SeparateFirefoxOverrideItems();
}

void ContextMenuMatcher::SeparateFirefoxOverrideItems() {
  FirefoxMenuState& state = *firefox_menu_;
  FirefoxMenuOverride& menu_override = *firefox_override_;
  size_t at = menu_override.item_count;
  size_t next = at + (menu_override.has_separator ? 1 : 0);
  bool needs_separator =
      menu_override.shows_items && next < menu_model_->GetItemCount();
  if (needs_separator == menu_override.has_separator) {
    return;
  }
  menu_override.has_separator = needs_separator;
  if (needs_separator) {
    menu_model_->InsertSeparatorAt(at, ui::NORMAL_SEPARATOR);
    ++state.start;
    ++state.end;
  } else {
    menu_model_->RemoveItemAt(at);
    --state.start;
    --state.end;
  }
}

}  // namespace extensions
