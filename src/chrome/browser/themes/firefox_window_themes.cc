// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/themes/firefox_window_themes.h"

#include <utility>

#include "base/memory/raw_ref.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/themes/browser_theme_provider_delegate.h"
#include "chrome/browser/themes/theme_properties.h"
#include "chrome/browser/themes/theme_service.h"
#include "chrome/browser/themes/theme_service_factory.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/grit/theme_resources.h"
#include "components/sessions/core/session_id.h"
#include "third_party/skia/include/core/SkCanvas.h"
#include "third_party/skia/include/core/SkImage.h"
#include "ui/color/color_mixer.h"
#include "ui/color/color_provider.h"
#include "ui/color/color_recipe.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/image/image_skia.h"

namespace {

using TP = ThemeProperties;

const char kUserDataKey[] = "firefox_window_themes";

// Firefox's toolbar over the frame, when a theme gives it no colour.
constexpr SkColor kDefaultToolbar = SkColorSetARGB(0x66, 0xFF, 0xFF, 0xFF);

bool Readable(SkColor text, SkColor background) {
  return color_utils::GetContrastRatio(
             color_utils::GetResultingPaintColor(text, background),
             background) >= color_utils::kMinimumVisibleContrastRatio;
}

gfx::Image Over(const SkBitmap& image, SkColor color) {
  SkBitmap result;
  result.allocN32Pixels(image.width(), image.height());
  SkCanvas canvas(result, SkSurfaceProps{});
  canvas.clear(color);
  canvas.drawImage(image.asImage(), 0, 0);
  result.setImmutable();
  return gfx::Image::CreateFrom1xBitmap(result);
}

// Null for an incognito window, which keeps its own look, as with the user's
// theme.
FirefoxWindowThemes* ThemesFor(const BrowserWindowInterface& window) {
  const Profile* profile = window.GetProfile();
  return profile->IsOffTheRecord() ? nullptr
                                   : static_cast<FirefoxWindowThemes*>(
                                         profile->GetUserData(kUserDataKey));
}

}  // namespace

FirefoxThemeSupplier::FirefoxThemeSupplier(
    const std::map<std::string, SkColor>& colors)
    : CustomThemeSupplier(ThemeType::kExtension) {
  const auto given = [&colors](const char* name) -> std::optional<SkColor> {
    const auto it = colors.find(name);
    return it == colors.end() ? std::nullopt : std::make_optional(it->second);
  };

  // Chromium needs opaque colours, so the toolbar's translucent one is laid
  // over the frame, as Firefox paints it.
  const SkColor frame =
      SkColorSetA(given("frame").value_or(TP::GetDefaultColor(
                      TP::COLOR_FRAME_ACTIVE, /*incognito=*/false)),
                  SK_AlphaOPAQUE);
  const SkColor frame_inactive =
      SkColorSetA(given("frame_inactive").value_or(frame), SK_AlphaOPAQUE);
  const SkColor toolbar = color_utils::GetResultingPaintColor(
      given("toolbar").value_or(kDefaultToolbar), frame);
  SetColor(TP::COLOR_FRAME_ACTIVE, frame);
  SetColor(TP::COLOR_FRAME_INACTIVE, frame_inactive);
  SetColor(TP::COLOR_TAB_BACKGROUND_INACTIVE_FRAME_ACTIVE, frame);
  SetColor(TP::COLOR_TAB_BACKGROUND_INACTIVE_FRAME_INACTIVE, frame_inactive);
  SetColor(TP::COLOR_TOOLBAR, toolbar);

  const std::optional<SkColor> frame_text = given("tab_background_text");
  if (frame_text) {
    SetColor(TP::COLOR_TAB_FOREGROUND_INACTIVE_FRAME_ACTIVE, *frame_text);
    SetColor(TP::COLOR_TAB_FOREGROUND_INACTIVE_FRAME_INACTIVE, *frame_text);
  }
  std::optional<SkColor> toolbar_text = given("toolbar_text");
  if (!toolbar_text) {
    // Firefox's other name for it.
    toolbar_text = given("bookmark_text");
  }
  if (!toolbar_text) {
    toolbar_text = frame_text;
  }
  if (toolbar_text) {
    SetColor(TP::COLOR_TOOLBAR_TEXT, *toolbar_text);
  }
  if (const auto icons = given("icons"); icons || toolbar_text) {
    SetColor(TP::COLOR_TOOLBAR_BUTTON_ICON, icons ? *icons : *toolbar_text);
  }
  if (const auto tab = given("tab_selected")) {
    const SkColor color = color_utils::GetResultingPaintColor(*tab, frame);
    SetColor(TP::COLOR_TAB_BACKGROUND_ACTIVE_FRAME_ACTIVE, color);
    SetColor(TP::COLOR_TAB_BACKGROUND_ACTIVE_FRAME_INACTIVE, color);
  }
  if (const auto tab_text = given("tab_text")) {
    SetColor(TP::COLOR_TAB_FOREGROUND_ACTIVE_FRAME_ACTIVE, *tab_text);
  }

  if (const auto field_given = given("toolbar_field")) {
    const SkColor field =
        color_utils::GetResultingPaintColor(*field_given, toolbar);
    const SkColor text =
        given("toolbar_field_text")
            .value_or(color_utils::GetColorWithMaxContrast(field));
    // What the address bar's colours come from.
    more_colors_[kColorToolbarBackgroundSubtleEmphasis] = field;
    SetColor(TP::COLOR_OMNIBOX_TEXT, text);
    // In Chromium the address bar's list has the field's text colour, and a
    // field in use the list's background, so Firefox's colours for these count
    // only where that text is readable.
    SkColor list = field;
    for (const char* name : {"toolbar_field_focus", "popup"}) {
      const SkColor color =
          color_utils::GetResultingPaintColor(given(name).value_or(list), list);
      if (Readable(text, color)) {
        list = color;
      }
    }
    SetColor(TP::COLOR_OMNIBOX_BACKGROUND, list);
    if (const auto highlight = given("popup_highlight")) {
      const SkColor selected =
          color_utils::GetResultingPaintColor(*highlight, list);
      const SkColor selected_text =
          given("popup_highlight_text").value_or(text);
      if (Readable(selected_text, selected)) {
        more_colors_[kColorOmniboxResultsBackgroundSelected] = selected;
        more_colors_[kColorOmniboxResultsTextSelected] = selected_text;
      }
    }
  }

  if (const auto ntp = given("ntp_background")) {
    const SkColor color = SkColorSetA(*ntp, SK_AlphaOPAQUE);
    SetColor(TP::COLOR_NTP_BACKGROUND, color);
    SetColor(TP::COLOR_NTP_TEXT,
             given("ntp_text")
                 .value_or(color_utils::GetColorWithMaxContrast(color)));
  }

  constexpr struct {
    const char* name;
    ui::ColorId ids[2];
  } kLines[] = {
      {"tab_background_separator",
       {kColorTabDividerFrameActive, kColorTabDividerFrameInactive}},
      {"toolbar_top_separator",
       {kColorToolbarTopSeparatorFrameActive,
        kColorToolbarTopSeparatorFrameInactive}},
      {"toolbar_field_border",
       {kColorLocationBarBorder, kColorLocationBarBorderOnMismatch}},
  };
  for (const auto& line : kLines) {
    if (const auto color = given(line.name)) {
      for (const ui::ColorId id : line.ids) {
        more_colors_[id] = *color;
      }
    }
  }

  SetFrameAndToolbarRelatedColors();
}

FirefoxThemeSupplier::~FirefoxThemeSupplier() = default;

void FirefoxThemeSupplier::SetFrameImage(const std::string& url,
                                         const SkBitmap& image) {
  frame_image_url_ = url;
  frame_image_ = image;
  images_[IDR_THEME_FRAME] = Over(image, colors_[TP::COLOR_FRAME_ACTIVE]);
  images_[IDR_THEME_FRAME_INACTIVE] =
      Over(image, colors_[TP::COLOR_FRAME_INACTIVE]);
  // With a frame image, Chromium paints an image in background tabs. A clear
  // one shows the frame behind them, as in Firefox.
  SkBitmap clear;
  clear.allocN32Pixels(1, 1);
  clear.eraseColor(SK_ColorTRANSPARENT);
  clear.setImmutable();
  images_[IDR_THEME_TAB_BACKGROUND] = gfx::Image::CreateFrom1xBitmap(clear);
  images_[IDR_THEME_TAB_BACKGROUND_INACTIVE] =
      images_[IDR_THEME_TAB_BACKGROUND];
}

bool FirefoxThemeSupplier::GetColor(int id, SkColor* color) const {
  const auto it = colors_.find(id);
  if (it == colors_.end()) {
    return false;
  }
  *color = it->second;
  return true;
}

gfx::Image FirefoxThemeSupplier::GetImageNamed(int id) const {
  const auto it = images_.find(id);
  return it == images_.end() ? gfx::Image() : it->second;
}

bool FirefoxThemeSupplier::HasCustomImage(int id) const {
  return images_.contains(id);
}

void FirefoxThemeSupplier::AddColorMixers(
    ui::ColorProvider* provider,
    const ui::ColorProviderKey& key) const {
  CustomThemeSupplier::AddColorMixers(provider, key);
  ui::ColorMixer& mixer = provider->AddMixer();
  for (const auto& [id, color] : more_colors_) {
    mixer[id] = {color};
  }
}

void FirefoxThemeSupplier::SetColor(int id, SkColor color) {
  colors_[id] = color;
}

FirefoxWindowTheme::FirefoxWindowTheme(std::string extension_id,
                                       base::DictValue details)
    : extension_id(std::move(extension_id)), details(std::move(details)) {}

FirefoxWindowTheme::~FirefoxWindowTheme() = default;

// Gives the theme that a window shows, or the user's own once it shows none.
class FirefoxWindowThemes::WindowProvider
    : public BrowserThemeProviderDelegate {
 public:
  WindowProvider(const FirefoxWindowThemes& themes,
                 Profile& profile,
                 int window_id)
      : themes_(themes),
        profile_(profile),
        window_id_(window_id),
        provider_(ThemeService::CreateBoundThemeProvider(&profile, this)) {}
  ~WindowProvider() override = default;

  ui::ThemeProvider* get() { return provider_.get(); }

  // BrowserThemeProviderDelegate:
  CustomThemeSupplier* GetThemeSupplier() const override {
    const FirefoxWindowTheme* theme = themes_->FindShown(window_id_);
    return theme ? theme->supplier.get() : OwnTheme().GetThemeSupplier();
  }
  bool ShouldUseCustomFrame() const override {
    return themes_->FindShown(window_id_) || OwnTheme().ShouldUseCustomFrame();
  }

 private:
  const BrowserThemeProviderDelegate& OwnTheme() const {
    return *ThemeServiceFactory::GetForProfile(&*profile_);
  }

  const raw_ref<const FirefoxWindowThemes> themes_;
  const raw_ref<Profile> profile_;
  const int window_id_;
  const std::unique_ptr<ui::ThemeProvider> provider_;
};

FirefoxWindowThemes::FirefoxWindowThemes() = default;
FirefoxWindowThemes::~FirefoxWindowThemes() = default;

// static
FirefoxWindowThemes& FirefoxWindowThemes::Get(Profile& profile) {
  Profile* original = profile.GetOriginalProfile();
  auto* themes =
      static_cast<FirefoxWindowThemes*>(original->GetUserData(kUserDataKey));
  if (!themes) {
    auto created = std::make_unique<FirefoxWindowThemes>();
    themes = created.get();
    original->SetUserData(kUserDataKey, std::move(created));
  }
  return *themes;
}

// static
const FirefoxWindowTheme* FirefoxWindowThemes::Shown(
    const BrowserWindowInterface& window) {
  const FirefoxWindowThemes* themes = ThemesFor(window);
  return themes ? themes->FindShown(window.GetSessionID().id()) : nullptr;
}

// static
ui::ThemeProvider* FirefoxWindowThemes::ShownProvider(
    BrowserWindowInterface& window) {
  const int window_id = window.GetSessionID().id();
  FirefoxWindowThemes* themes = ThemesFor(window);
  if (!themes || !themes->FindShown(window_id)) {
    return nullptr;
  }
  std::unique_ptr<WindowProvider>& provider = themes->providers_[window_id];
  if (!provider) {
    provider = std::make_unique<WindowProvider>(*themes, *window.GetProfile(),
                                                window_id);
  }
  return provider->get();
}

// static
std::optional<ui::ColorProviderKey::ColorMode> FirefoxWindowThemes::ColorMode(
    const BrowserWindowInterface& window) {
  const FirefoxWindowThemes* themes = ThemesFor(window);
  const FirefoxWindowTheme* theme =
      themes ? themes->Find(window.GetSessionID().id()) : nullptr;
  return theme ? theme->color_mode : std::nullopt;
}

FirefoxWindowTheme* FirefoxWindowThemes::Find(
    std::optional<int> window_id) const {
  if (window_id) {
    const auto it = by_window.find(*window_id);
    if (it != by_window.end()) {
      return it->second.get();
    }
  }
  return for_all ? for_all.get() : own.get();
}

const FirefoxWindowTheme* FirefoxWindowThemes::FindShown(int window_id) const {
  const FirefoxWindowTheme* theme = Find(window_id);
  if (theme && !theme->supplier) {
    theme = own.get();
  }
  return theme && theme->supplier ? theme : nullptr;
}
