// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_FIREFOX_ACTION_VALUES_H_
#define EXTENSIONS_BROWSER_FIREFOX_ACTION_VALUES_H_

#include <optional>

#include "third_party/skia/include/core/SkColor.h"

namespace content {
class BrowserContext;
}

namespace extensions {

class Extension;
class ExtensionAction;
class IconImage;
struct ActionInfo;

// Firefox add-ons (dubna's webextensions/README.md): an action's values as
// Firefox gives them. ExtensionAction makes this class a friend, so that it
// can read and clear one value of a tab, a window or the global one.
class FirefoxActionValues {
 public:
  // The values that Firefox's null clears.
  enum class Value {
    kTitle,
    kPopup,
    kIcon,
    kBadgeBackgroundColor,
    kBadgeTextColor,
  };

  // Clears `value` at `key`, a tab's or a window's ID or kDefaultTabId, as
  // Firefox's null does: a tab's or a window's value goes, so that the next
  // level's shows, and the global value goes back to the one in `defaults`, an
  // action made from the manifest.
  static void Clear(ExtensionAction& action,
                    const ExtensionAction& defaults,
                    Value value,
                    int key);

  // The badge colour to store for the one that `extension` sets. Chromium takes
  // a transparent colour for none, so a Firefox add-on's gets the least alpha
  // instead, which BadgeBackgroundColor() and BadgeTextColor() take back.
  static SkColor StoredBadgeColor(const Extension& extension, SkColor color);

  // The badge background of the tab: for a Firefox add-on
  // (extensions/common/firefox_add_on.h) with none set for the tab, its window
  // or globally, Firefox's default, [217, 0, 0, 255]. Chromium has none, and
  // paints a grey badge. The default isn't a global value, so that
  // ExtensionActionStorageManager still restores the add-on's own.
  static SkColor BadgeBackgroundColor(const ExtensionAction& action,
                                      const Extension& extension,
                                      int tab_id);

  // The badge text colour that Firefox gives a Firefox add-on: the colour set
  // for the tab, its window or globally, or else black or white, whichever
  // contrasts more with BadgeBackgroundColor(). Chromium gives transparent
  // black, and paints a colour of its own.
  static SkColor BadgeTextColor(const ExtensionAction& action,
                                const Extension& extension,
                                int tab_id);

  // Whether the page action shows on the tab's page by its show_matches and
  // hide_matches (extensions/common/firefox_page_action.h), or nullopt to
  // forget the tab. GetIsVisible() reads it under show() and hide().
  static void SetShowMatches(ExtensionAction& action,
                             int tab_id,
                             std::optional<bool> matches);

  // show() or hide() for a tab of a page action with show_matches: the tab
  // keeps the value, also where it is the one that show_matches gives, so
  // that it wins over show_matches until the tab navigates. Returns false for
  // another action, whose show() and hide() stay Chromium's.
  static bool ShowOrHide(ExtensionAction& action,
                         const Extension& extension,
                         int tab_id,
                         bool visible);

  // Gives `action`, made from `info`, the icons of the manifest's theme_icons
  // (extensions/common/firefox_theme_icons.h): the ones for dark text as its
  // default icon, and the ones for light text as LightIconImage(). Before the
  // default icon's image is made.
  static void SetThemeIcons(ExtensionAction& action,
                            content::BrowserContext* context,
                            const Extension& extension,
                            const ActionInfo& info);

  // Null without theme_icons.
  static IconImage* LightIconImage(ExtensionAction& action);
};

}  // namespace extensions

#endif  // EXTENSIONS_BROWSER_FIREFOX_ACTION_VALUES_H_
