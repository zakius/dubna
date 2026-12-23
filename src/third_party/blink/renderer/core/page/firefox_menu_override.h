// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef THIRD_PARTY_BLINK_RENDERER_CORE_PAGE_FIREFOX_MENU_OVERRIDE_H_
#define THIRD_PARTY_BLINK_RENDERER_CORE_PAGE_FIREFOX_MENU_OVERRIDE_H_

namespace blink {

class LocalFrame;
struct ContextMenuData;

// Firefox add-ons (dubna's webextensions/README.md): moves the override that
// menus.overrideContext() set for this menu, if it did, to `data`, the menu
// that opens in `frame` (public/web/web_firefox_menu_override.h).
void TakeFirefoxMenuOverride(const LocalFrame& frame, ContextMenuData& data);

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_CORE_PAGE_FIREFOX_MENU_OVERRIDE_H_
