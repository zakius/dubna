// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_UI_EXTENSIONS_FIREFOX_THEME_ICON_IMAGE_H_
#define CHROME_BROWSER_UI_EXTENSIONS_FIREFOX_THEME_ICON_IMAGE_H_

#include "base/auto_reset.h"

namespace content {
class WebContents;
}

namespace gfx {
class ImageSkia;
}

namespace ui {
class ImageModel;
}

// Firefox add-ons (dubna's webextensions/README.md): the picture of an action
// with theme_icons (extensions/common/firefox_theme_icons.h), its `dark` one
// next to dark text and its `light` one next to light text. The button picks
// it by its own colours whenever it paints, so it follows a theme. Android's
// buttons take only a finished picture: there the colour scheme of
// `web_contents` picks it, and the add-on's next update picks again.
ui::ImageModel FirefoxThemeIconImage(const gfx::ImageSkia& dark,
                                     const gfx::ImageSkia& light,
                                     content::WebContents* web_contents);

// While it lives, FirefoxThemeIconImage() is for the Extensions menu, whose
// text can be dark while the toolbar's is light: a theme's toolbar colours
// don't reach it.
class ScopedFirefoxMenuThemeIcons {
 public:
  ScopedFirefoxMenuThemeIcons();
  ScopedFirefoxMenuThemeIcons(const ScopedFirefoxMenuThemeIcons&) = delete;
  ScopedFirefoxMenuThemeIcons& operator=(const ScopedFirefoxMenuThemeIcons&) =
      delete;
  ~ScopedFirefoxMenuThemeIcons();

 private:
  base::AutoReset<bool> in_menu_;
};

#endif  // CHROME_BROWSER_UI_EXTENSIONS_FIREFOX_THEME_ICON_IMAGE_H_
