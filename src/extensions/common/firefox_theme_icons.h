// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_COMMON_FIREFOX_THEME_ICONS_H_
#define EXTENSIONS_COMMON_FIREFOX_THEME_ICONS_H_

#include "extensions/common/icons/extension_icon_set.h"

namespace extensions {

class Extension;
struct ActionInfo;

// Firefox add-ons (dubna's webextensions/README.md): the icons of an action
// with "theme_icons", a list of {"dark": path, "light": path, "size": px}.
// Firefox names each icon after the text it goes with, so the dark one is for
// dark text, on a light toolbar.
struct FirefoxThemeIcons {
  FirefoxThemeIcons();
  FirefoxThemeIcons(const FirefoxThemeIcons&);
  ~FirefoxThemeIcons();

  ExtensionIconSet dark;
  ExtensionIconSet light;
};

// The icons of `action`, the browser_action or action of the Firefox add-on
// `extension`. As in Firefox, theme_icons replaces the default icon (without
// one, the add-on's own) only at the sizes it has. Both sets are empty without
// theme_icons, for a page action and for another extension.
FirefoxThemeIcons GetFirefoxThemeIcons(const Extension& extension,
                                       const ActionInfo& action);

}  // namespace extensions

#endif  // EXTENSIONS_COMMON_FIREFOX_THEME_ICONS_H_
