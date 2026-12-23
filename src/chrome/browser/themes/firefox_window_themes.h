// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_THEMES_FIREFOX_WINDOW_THEMES_H_
#define CHROME_BROWSER_THEMES_FIREFOX_WINDOW_THEMES_H_

#include <map>
#include <memory>
#include <optional>
#include <string>

#include "base/containers/flat_map.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/supports_user_data.h"
#include "base/values.h"
#include "chrome/browser/themes/custom_theme_supplier.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/base/theme_provider.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider_key.h"
#include "ui/gfx/image/image.h"

class BrowserWindowInterface;
class Profile;

// Firefox add-ons (dubna's webextensions/README.md): the look of a Firefox
// add-on's theme, from Firefox's colour keys.
class FirefoxThemeSupplier : public CustomThemeSupplier {
 public:
  explicit FirefoxThemeSupplier(const std::map<std::string, SkColor>& colors);

  // Firefox's images.theme_frame, over the frame's colour. `url` is where it
  // came from. Before the supplier is shown.
  void SetFrameImage(const std::string& url, const SkBitmap& image);
  const std::string& frame_image_url() const { return frame_image_url_; }
  const SkBitmap& frame_image() const { return frame_image_; }

  // CustomThemeSupplier:
  bool GetColor(int id, SkColor* color) const override;
  gfx::Image GetImageNamed(int id) const override;
  bool HasCustomImage(int id) const override;
  void AddColorMixers(ui::ColorProvider* provider,
                      const ui::ColorProviderKey& key) const override;

 protected:
  ~FirefoxThemeSupplier() override;
  void SetColor(int id, SkColor color) override;

 private:
  // By ThemeProperties' IDs, as in Chromium's theme extensions.
  base::flat_map<int, SkColor> colors_;
  // Colours that a Chromium theme extension can't give.
  base::flat_map<ui::ColorId, SkColor> more_colors_;
  std::string frame_image_url_;
  SkBitmap frame_image_;
  base::flat_map<int, gfx::Image> images_;
};

// A theme that theme.update() gave, or a static theme of the manifest.
struct FirefoxWindowTheme {
  FirefoxWindowTheme(std::string extension_id, base::DictValue details);
  ~FirefoxWindowTheme();

  const std::string extension_id;
  // What the add-on gave, which getCurrent() gives back.
  const base::DictValue details;
  // Null for a theme without colours, which leaves the user's own in place.
  scoped_refptr<FirefoxThemeSupplier> supplier;
  // Dark or light, where the add-on says which.
  std::optional<ui::ColorProviderKey::ColorMode> color_mode;
  base::WeakPtrFactory<FirefoxWindowTheme> weak_factory{this};
};

// The themes that Firefox add-ons gave a profile's windows. ThemeAPI fills it
// and BrowserWidget shows it, in place of ThemeService's theme. That is the
// user's own and never changes for theme.update()'s: they are only in memory,
// so the user's is back once they are gone, also after a crash.
struct FirefoxWindowThemes : public base::SupportsUserData::Data {
  FirefoxWindowThemes();
  ~FirefoxWindowThemes() override;

  static FirefoxWindowThemes& Get(Profile& profile);

  // The theme whose colours `window` shows, or null for the user's own theme.
  static const FirefoxWindowTheme* Shown(const BrowserWindowInterface& window);
  // The provider of that theme, or null too. It stays while the profile does,
  // since pages keep the one they got, and always gives the window's look of
  // the moment.
  static ui::ThemeProvider* ShownProvider(BrowserWindowInterface& window);
  // Dark or light, where the theme of `window` says which.
  static std::optional<ui::ColorProviderKey::ColorMode> ColorMode(
      const BrowserWindowInterface& window);

  // The theme of the window with this ID, or without one the theme of all
  // windows; null for none.
  FirefoxWindowTheme* Find(std::optional<int> window_id) const;
  // Shown() of the window with this ID.
  const FirefoxWindowTheme* FindShown(int window_id) const;

  // theme.update()'s, for one window or for every other window.
  std::map<int, std::unique_ptr<FirefoxWindowTheme>> by_window;
  std::unique_ptr<FirefoxWindowTheme> for_all;
  // The user's own theme, while that is a Firefox add-on's static theme:
  // ThemeService's current theme extension, whose colours only this has.
  std::unique_ptr<FirefoxWindowTheme> own;

 private:
  class WindowProvider;
  // By window. A closed window's stays.
  std::map<int, std::unique_ptr<WindowProvider>> providers_;
};

#endif  // CHROME_BROWSER_THEMES_FIREFOX_WINDOW_THEMES_H_
