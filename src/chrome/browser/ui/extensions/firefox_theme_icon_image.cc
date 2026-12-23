// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/ui/extensions/firefox_theme_icon_image.h"

#include "base/functional/bind.h"
#include "build/build_config.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "content/public/browser/web_contents.h"
#include "ui/base/models/image_model.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/color/color_provider_key.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/image/image_skia.h"

namespace {

bool g_in_menu = false;

#if !BUILDFLAG(IS_ANDROID)
gfx::ImageSkia PickImage(const gfx::ImageSkia& dark,
                         const gfx::ImageSkia& light,
                         ui::ColorId text,
                         const ui::ColorProvider* color_provider) {
  return color_utils::IsDark(color_provider->GetColor(text)) ? dark : light;
}
#endif

}  // namespace

ui::ImageModel FirefoxThemeIconImage(const gfx::ImageSkia& dark,
                                     const gfx::ImageSkia& light,
                                     content::WebContents* web_contents) {
#if BUILDFLAG(IS_ANDROID)
  const bool light_text =
      web_contents &&
      web_contents->GetColorMode() == ui::ColorProviderKey::ColorMode::kDark;
  return ui::ImageModel::FromImageSkia(light_text ? light : dark);
#else
  ui::ColorId text = kColorToolbarText;
  if (g_in_menu) {
    text = ui::kColorLabelForeground;
  }
  return ui::ImageModel::FromImageGenerator(
      base::BindRepeating(&PickImage, dark, light, text), dark.size());
#endif
}

ScopedFirefoxMenuThemeIcons::ScopedFirefoxMenuThemeIcons()
    : in_menu_(&g_in_menu, true) {}
ScopedFirefoxMenuThemeIcons::~ScopedFirefoxMenuThemeIcons() = default;
