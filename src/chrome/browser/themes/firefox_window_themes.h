// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_THEMES_FIREFOX_WINDOW_THEMES_H_
#define CHROME_BROWSER_THEMES_FIREFOX_WINDOW_THEMES_H_

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/containers/flat_map.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/supports_user_data.h"
#include "base/values.h"
#include "chrome/browser/themes/custom_theme_supplier.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/base/theme_provider.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider_key.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/geometry/size_f.h"
#include "ui/gfx/image/image.h"
#include "ui/gfx/image/image_skia.h"

class BrowserWindowInterface;
class Profile;

namespace gfx {
class Canvas;
class Rect;
}  // namespace gfx

namespace views {
class View;
}  // namespace views

// How large a window's contents are, and where the bottom of its toolbars is in
// them. Both 0 while the window opens or closes.
struct FirefoxThemeArea {
  bool operator==(const FirefoxThemeArea&) const = default;
  gfx::Size window;
  int toolbars_bottom = 0;
};

// What of a window a theme's images can show behind.
enum class FirefoxThemePart { kToolbar, kSelectedTab };

// One of a Firefox theme's images: images.theme_frame or one of
// images.additional_backgrounds.
struct FirefoxThemeImage {
  // Null for one that the theme leaves out or that can't be read.
  gfx::ImageSkia image;
  // Whether it has an aspect ratio but no size, as an SVG with only a viewBox:
  // CSS makes it as large as fits.
  bool fits = false;
};

// Firefox add-ons (dubna's webextensions/README.md): the look of a Firefox
// add-on's theme, from Firefox's colour keys.
class FirefoxThemeSupplier : public CustomThemeSupplier {
 public:
  explicit FirefoxThemeSupplier(const std::map<std::string, SkColor>& colors);

  // The theme's images in the order of ImageValues(), to show as `details`
  // says. Before the supplier is shown.
  void SetImages(const base::DictValue& details,
                 std::vector<FirefoxThemeImage> images);
  // The images that SetImages() got, and the ImageValues() they are of.
  const std::vector<FirefoxThemeImage>& images() const { return images_; }
  const base::ListValue& image_values() const { return image_values_; }

  // The values of images.theme_frame, null when there is none, and of
  // images.additional_backgrounds. Empty for a theme with neither.
  static base::ListValue ImageValues(const base::DictValue& details);
  // Whether the images are on the toolbars alone, not on the whole window.
  static bool ImagesOnToolbars(const base::DictValue& details);

  // The frame of a window: the images over the frame's colour, for the frame
  // image's ID `id`.
  gfx::ImageSkia FrameImage(int id, const FirefoxThemeArea& area) const;

  // Whether the images show behind `part`: its colour is translucent.
  bool ShowsImagesBehind(FirefoxThemePart part) const;
  // Paints the frame and the colour of `part` over it, into `rect` of the
  // window's contents, whose coordinates `canvas` has.
  void PaintBehind(gfx::Canvas& canvas,
                   FirefoxThemePart part,
                   const gfx::Rect& rect,
                   const FirefoxThemeArea& area) const;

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
  class FrameImageSource;
  // Where an image is, as properties.additional_backgrounds_alignment and
  // _tiling say.
  struct Placement {
    // 0 at the left and top, 1 at the right and bottom.
    float x;
    float y;
    bool repeat_x;
    bool repeat_y;
    // A gradient, which has no size of its own.
    bool fills;
    // As properties.additional_backgrounds_size says: CSS's background-size.
    std::string size;
  };

  static gfx::SizeF ShownSize(const FirefoxThemeImage& image,
                              const Placement& placement,
                              const gfx::Rect& box);
  // How tall the box is that the images are placed in.
  int BoxHeight(const FirefoxThemeArea& area) const;
  // Paints the images, the first one on top, into `box`.
  void PaintImages(gfx::Canvas& canvas, const gfx::Rect& box) const;

  // By ThemeProperties' IDs, as in Chromium's theme extensions.
  base::flat_map<int, SkColor> colors_;
  // Colours that a Chromium theme extension can't give.
  base::flat_map<ui::ColorId, SkColor> more_colors_;
  // Backgrounds of the browser's own texts, which show only where those stay
  // readable.
  base::flat_map<ui::ColorId, SkColor> backgrounds_;
  // The translucent colours of the parts that the images show behind.
  base::flat_map<FirefoxThemePart, SkColor> translucent_;
  // The text in side panels, shown where it is readable.
  std::optional<SkColor> sidebar_text_;

  base::ListValue image_values_;
  std::vector<FirefoxThemeImage> images_;
  std::vector<Placement> placements_;
  bool images_on_toolbars_ = false;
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
  // Paints what is behind `view`, which is `part` of `window`, where the images
  // of its theme show there. False where they don't, and nothing is painted.
  static bool PaintBehind(gfx::Canvas& canvas,
                          const views::View& view,
                          FirefoxThemePart part,
                          const BrowserWindowInterface& window);
  // After a layout of `window`: its images may have moved, also behind a view
  // that stayed where it was.
  static void OnLayout(const BrowserWindowInterface& window);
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
