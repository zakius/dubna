// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef THIRD_PARTY_BLINK_PUBLIC_WEB_WEB_FIREFOX_MENU_OVERRIDE_H_
#define THIRD_PARTY_BLINK_PUBLIC_WEB_WEB_FIREFOX_MENU_OVERRIDE_H_

#include <string>

#include "third_party/blink/public/mojom/context_menu/context_menu.mojom-shared.h"
#include "third_party/blink/public/platform/web_common.h"

namespace blink {

class WebLocalFrame;

// Firefox add-ons (dubna's webextensions/README.md): menus.overrideContext(),
// which a page of a Firefox add-on calls in its contextmenu event
// (extensions/renderer/api/firefox_menu_override_context.h). The context menu
// that opens as that event ends carries the override to the browser
// (ContextMenuData::firefox_menu_override), which builds the menu from it
// (chrome/browser/extensions/firefox_menu_override.h).

// The next context menu gets this override if it opens in a document of the
// origin of `frame`'s, as in Firefox. A second call replaces the first. `id`
// is that of the tab or of the bookmark that `kind` is for.
BLINK_EXPORT void SetFirefoxMenuOverride(WebLocalFrame& frame,
                                         mojom::FirefoxMenuOverrideKind kind,
                                         const std::string& id);

// Forgets the override. The caller does it in a task of its own after
// SetFirefoxMenuOverride(), by when the event has ended: without a menu when
// the page prevented it, or when there was no contextmenu event at all.
BLINK_EXPORT void ClearFirefoxMenuOverride();

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_PUBLIC_WEB_WEB_FIREFOX_MENU_OVERRIDE_H_
