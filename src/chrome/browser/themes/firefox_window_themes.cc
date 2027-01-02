// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/themes/firefox_window_themes.h"

#include <algorithm>
#include <string_view>
#include <utility>

#include "base/functional/bind.h"
#include "base/memory/raw_ref.h"
#include "base/memory/ref_counted_memory.h"
#include "base/no_destructor.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "cc/paint/paint_flags.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/themes/browser_theme_provider_delegate.h"
#include "chrome/browser/themes/theme_properties.h"
#include "chrome/browser/themes/theme_service.h"
#include "chrome/browser/themes/theme_service_factory.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/global_browser_collection.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/view_ids.h"
#include "chrome/grit/theme_resources.h"
#include "components/sessions/core/session_id.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "third_party/skia/include/core/SkTileMode.h"
#include "ui/base/base_window.h"
#include "ui/color/color_mixer.h"
#include "ui/color/color_provider.h"
#include "ui/color/color_recipe.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/size_conversions.h"
#include "ui/gfx/image/canvas_image_source.h"
#include "ui/views/view.h"
#include "ui/views/widget/widget.h"
#include "ui/views/window/client_view.h"

namespace {

using TP = ThemeProperties;

const char kUserDataKey[] = "firefox_window_themes";

// Firefox's toolbar over the frame, and its address bar over the toolbar, when
// a theme gives them no colour.
constexpr SkColor kDefaultToolbar = SkColorSetARGB(0x66, 0xFF, 0xFF, 0xFF);
constexpr SkColor kDefaultField = SkColorSetARGB(0xCC, 0xFF, 0xFF, 0xFF);

bool Readable(SkColor text, SkColor background) {
  return color_utils::GetContrastRatio(
             color_utils::GetResultingPaintColor(text, background),
             background) >= color_utils::kMinimumVisibleContrastRatio;
}

// `color`, or what the browser has there where its texts wouldn't be readable
// on that: panels and side bars have many texts of their own colours, links
// among them, and a theme names one at most.
ui::ColorTransform WhereReadable(SkColor color) {
  return base::BindRepeating(
      [](SkColor color, SkColor browsers, const ui::ColorMixer& mixer) {
        const auto contrast = [&](ui::ColorId text) {
          return color_utils::GetContrastRatio(mixer.GetResultColor(text),
                                               color);
        };
        return contrast(ui::kColorSysOnSurfaceSubtle) >=
                           color_utils::kMinimumReadableContrastRatio &&
                       contrast(ui::kColorSysPrimary) >=
                           color_utils::kMinimumVisibleContrastRatio
                   ? color
                   : browsers;
      },
      color);
}

// `color` over `background`, or what the browser has there where it wouldn't be
// readable: a theme's text may come without its background, or the background
// may be left out above.
ui::ColorTransform WhereReadableOn(SkColor color, ui::ColorId background) {
  return base::BindRepeating(
      [](SkColor color, ui::ColorId background, SkColor browsers,
         const ui::ColorMixer& mixer) {
        const SkColor behind = mixer.GetResultColor(background);
        return Readable(color, behind)
                   ? color_utils::GetResultingPaintColor(color, behind)
                   : browsers;
      },
      color, background);
}

// Chromium's dimmed text and icons of the address bar, from its text.
SkColor Dimmed(SkColor text, SkColor background) {
  return color_utils::BlendForMinContrast(
             text, text,
             color_utils::BlendForMinContrast(background, background).color)
      .color;
}
SkColor IconOn(SkColor text, SkColor background) {
  return color_utils::BlendForMinContrast(
             color_utils::DeriveDefaultIconColor(text), background)
      .color;
}

// The colours that have only to be put in their place.
constexpr struct {
  const char* name;
  ui::ColorId ids[2];
} kPlainColors[] = {
    {"tab_background_separator",
     {kColorTabDividerFrameActive, kColorTabDividerFrameInactive}},
    {"tab_line", {kColorTabOutline, kColorTabOutline}},
    {"tab_loading", {kColorTabThrobber, kColorTabThrobber}},
    {"toolbar_top_separator",
     {kColorToolbarTopSeparatorFrameActive,
      kColorToolbarTopSeparatorFrameInactive}},
    {"toolbar_bottom_separator",
     {kColorToolbarContentAreaSeparator, kColorToolbarContentAreaSeparator}},
    {"toolbar_vertical_separator",
     {kColorToolbarExtensionSeparatorEnabled,
      kColorBookmarkBarSeparatorChromeRefresh}},
    {"toolbar_field_border",
     {kColorLocationBarBorder, kColorLocationBarBorderOnMismatch}},
    {"toolbar_field_border_focus",
     {kColorLocationBarFocusRing, kColorLocationBarFocusRing}},
    {"ntp_card_background",
     {kColorNewTabPageMostVisitedTileBackground,
      kColorNewTabPageMostVisitedTileBackground}},
    {"popup_border", {ui::kColorMenuBorder, ui::kColorBubbleBorder}},
};

// The menus' other colours: how much of the text's colour each has over
// Firefox's popup colour. The main menu's cards and buttons have colours of
// their own in Chromium, which a menu of any other colour could hide.
constexpr SkAlpha kText = SK_AlphaOPAQUE;
constexpr SkAlpha kSubtleText = 0xB3;
constexpr SkAlpha kDisabledText = 0x61;
constexpr SkAlpha kLine = 0x33;
constexpr SkAlpha kHover = 0x24;
constexpr SkAlpha kCard = 0x14;
constexpr struct {
  ui::ColorId id;
  SkAlpha text;
} kMenuColors[] = {
    {ui::kColorMenuBackground, SK_AlphaTRANSPARENT},
    {ui::kColorMenuItemForeground, kText},
    {ui::kColorMenuItemForegroundSecondary, kSubtleText},
    {ui::kColorMenuItemForegroundDisabled, kDisabledText},
    {ui::kColorMenuIcon, kSubtleText},
    {ui::kColorMenuIconDisabled, kDisabledText},
    {ui::kColorMenuDropmarker, kSubtleText},
    {ui::kColorMenuBorder, kLine},
    {ui::kColorMenuSeparator, kLine},
    {ui::kColorMenuItemBackgroundSelected, kHover},
    {ui::kColorMenuItemBackgroundHighlighted, kCard},
    {ui::kColorMenuButtonBackground, kCard},
    {ui::kColorAppMenuProfileRowBackground, kCard},
    {ui::kColorAppMenuUpgradeRowBackground, kCard},
    {ui::kColorAppMenuUpgradeRowSubstringForeground, kText},
    {ui::kColorAppMenuRowBackgroundHovered, kHover},
    {kColorAppMenuYourChromeBackground, kCard},
    {kColorAppMenuYourChromeForeground, kText},
    {kColorAppMenuToolsAndActionsBackground, kCard},
    {kColorAppMenuToolsAndActionsForeground, kText},
    {kColorAppMenuZoomButtonBackground, kCard},
    {kColorAppMenuZoomButtonHover, kHover},
    {kColorAppMenuZoomSeparator, kLine},
    {kColorAppMenuBlockButtonBackground, SK_AlphaTRANSPARENT},
    {kColorAppMenuBlockButtonBackgroundHovered, kHover},
    {kColorAppMenuBlockButtonBorder, kLine},
    {kColorAppMenuBlockButtonForeground, kText},
    {kColorAppMenuFooterButtonForeground, kText},
    {kColorAppMenuFooterButtonForegroundHovered, kText},
    {kColorAppMenuFooterButtonBackgroundHovered, kHover},
};

// The strings of a list, empty without one.
std::vector<std::string> Strings(const base::ListValue* list) {
  std::vector<std::string> result;
  if (list) {
    for (const base::Value& value : *list) {
      result.push_back(value.is_string() ? value.GetString() : std::string());
    }
  }
  return result;
}

// A width or height of properties.additional_backgrounds_size for a box of
// `whole`: a percentage or pixels. Null for `auto` and for CSS's other units,
// which no theme needs.
std::optional<float> CssLength(std::string_view text, float whole) {
  double value = 0;
  if (text.ends_with("%")) {
    text.remove_suffix(1);
    return base::StringToDouble(text, &value)
               ? std::make_optional<float>(whole * value / 100)
               : std::nullopt;
  }
  if (text.ends_with("px")) {
    text.remove_suffix(2);
    return base::StringToDouble(text, &value) ? std::make_optional<float>(value)
                                              : std::nullopt;
  }
  return std::nullopt;
}

// Null for an incognito window, which keeps its own look, as with the user's
// theme.
FirefoxWindowThemes* ThemesFor(const BrowserWindowInterface& window) {
  const Profile* profile = window.GetProfile();
  return profile->IsOffTheRecord() ? nullptr
                                   : static_cast<FirefoxWindowThemes*>(
                                         profile->GetUserData(kUserDataKey));
}

// The contents of a window, null while it opens or closes.
views::View* Contents(const BrowserWindowInterface& window) {
  views::Widget* widget = window.GetWindow()
                              ? views::Widget::GetWidgetForNativeWindow(
                                    window.GetWindow()->GetNativeWindow())
                              : nullptr;
  return widget ? widget->client_view() : nullptr;
}

FirefoxThemeArea Measure(const views::View& contents) {
  FirefoxThemeArea area{.window = contents.size()};
  for (const int id : {VIEW_ID_TOOLBAR, VIEW_ID_BOOKMARK_BAR}) {
    const views::View* bar = contents.GetViewByID(id);
    if (bar && bar->IsDrawn()) {
      area.toolbars_bottom = std::max(area.toolbars_bottom,
                                      views::View::ConvertRectToTarget(
                                          bar, &contents, bar->GetLocalBounds())
                                          .bottom());
    }
  }
  return area;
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
  SkColor frame = given("frame").value_or(
      TP::GetDefaultColor(TP::COLOR_FRAME_ACTIVE, /*incognito=*/false));
  // Firefox ignores the frame's opacity, but shows white for `transparent`.
  frame = SkColorGetA(frame) == SK_AlphaTRANSPARENT
              ? SK_ColorWHITE
              : SkColorSetA(frame, SK_AlphaOPAQUE);
  const SkColor frame_inactive =
      SkColorSetA(given("frame_inactive").value_or(frame), SK_AlphaOPAQUE);
  const SkColor toolbar = color_utils::GetResultingPaintColor(
      given("toolbar").value_or(kDefaultToolbar), frame);
  // A theme's text colour for one of its backgrounds, or black or white.
  const auto text_on = [&given](const char* name, SkColor background) {
    return color_utils::GetResultingPaintColor(
        given(name).value_or(color_utils::GetColorWithMaxContrast(background)),
        background);
  };
  SetColor(TP::COLOR_FRAME_ACTIVE, frame);
  SetColor(TP::COLOR_FRAME_INACTIVE, frame_inactive);
  SetColor(TP::COLOR_TAB_BACKGROUND_INACTIVE_FRAME_ACTIVE, frame);
  SetColor(TP::COLOR_TAB_BACKGROUND_INACTIVE_FRAME_INACTIVE, frame_inactive);
  SetColor(TP::COLOR_TOOLBAR, toolbar);

  std::optional<SkColor> frame_text = given("tab_background_text");
  if (frame_text) {
    // Firefox ignores its opacity too: `transparent` is black.
    frame_text = SkColorSetA(*frame_text, SK_AlphaOPAQUE);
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
  const auto tab = given("tab_selected");
  if (tab) {
    const SkColor color = color_utils::GetResultingPaintColor(*tab, frame);
    SetColor(TP::COLOR_TAB_BACKGROUND_ACTIVE_FRAME_ACTIVE, color);
    SetColor(TP::COLOR_TAB_BACKGROUND_ACTIVE_FRAME_INACTIVE, color);
  }
  const auto tab_text = given("tab_text");
  if (tab_text) {
    SetColor(TP::COLOR_TAB_FOREGROUND_ACTIVE_FRAME_ACTIVE, *tab_text);
  }

  // As in Firefox, the images show behind a translucent toolbar and selected
  // tab, and the theme's text there is right for them. Without one, the
  // browser's own text is readable only on the plain colour.
  const SkColor toolbar_given = given("toolbar").value_or(kDefaultToolbar);
  if (toolbar_text && SkColorGetA(toolbar_given) != SK_AlphaOPAQUE) {
    translucent_[FirefoxThemePart::kToolbar] = toolbar_given;
  }
  const SkColor tab_given = tab.value_or(toolbar_given);
  if ((tab_text || toolbar_text) && SkColorGetA(tab_given) != SK_AlphaOPAQUE) {
    translucent_[FirefoxThemePart::kSelectedTab] = tab_given;
  }

  // Chromium paints these over the button's icon, not behind it.
  constexpr SkAlpha kMaxButtonAlpha = 0x66;
  for (const auto& [name, id] :
       {std::pair("button_background_hover", kColorToolbarInkDropHover),
        std::pair("button_background_active", kColorToolbarInkDropRipple)}) {
    if (const auto color = given(name)) {
      more_colors_[id] = SkColorSetA(
          *color, std::min<SkAlpha>(SkColorGetA(*color), kMaxButtonAlpha));
    }
  }

  // The find bar has the toolbar's colours and the address bar's field.
  const SkColor bar_text = color_utils::GetResultingPaintColor(
      toolbar_text.value_or(color_utils::GetColorWithMaxContrast(toolbar)),
      toolbar);
  more_colors_[kColorFindBarBackground] = toolbar;
  more_colors_[kColorFindBarMatchCount] = bar_text;
  more_colors_[kColorFindBarButtonIcon] = bar_text;
  more_colors_[kColorFindBarButtonIconDisabled] =
      color_utils::AlphaBlend(bar_text, toolbar, kDisabledText);

  // Behind the address bar's list, and behind its field in use.
  SkColor list = toolbar;
  const auto focus_given = given("toolbar_field_focus");
  if (given("toolbar_field") || focus_given) {
    const SkColor field_given = given("toolbar_field").value_or(kDefaultField);
    const SkColor field =
        color_utils::GetResultingPaintColor(field_given, toolbar);
    const SkColor field_text = text_on("toolbar_field_text", field);
    // What the address bar's colours come from.
    more_colors_[kColorToolbarBackgroundSubtleEmphasis] = field;
    more_colors_[kColorLocationBarText] = field_text;
    more_colors_[kColorLocationBarTextDimmed] = Dimmed(field_text, field);
    more_colors_[kColorOmniboxActionIcon] = IconOn(field_text, field);
    more_colors_[kColorFindBarTextfieldBackground] = field;
    more_colors_[kColorFindBarForeground] = field_text;

    // The field in use, whose colours its list has too. As in Firefox, it is
    // at least 90% opaque, and black or white is the text on one made so.
    constexpr SkAlpha kMinAlpha = 0xE6;
    std::optional<SkColor> focus_text = given("toolbar_field_text_focus");
    SkColor focus = focus_given.value_or(field_given);
    if (SkColorGetA(focus) < kMinAlpha) {
      focus = SkColorSetA(focus, kMinAlpha);
      focus_text = color_utils::GetColorWithMaxContrast(
          SkColorSetA(focus, SK_AlphaOPAQUE));
    }
    list = color_utils::GetResultingPaintColor(focus, field);
    if (!focus_text && focus_given && !Readable(field_text, list)) {
      // The theme says nothing of the text there, which it may not know of.
      focus_text = color_utils::GetColorWithMaxContrast(list);
    }
    const SkColor text = focus_text.value_or(field_text);
    SetColor(TP::COLOR_OMNIBOX_TEXT, text);
    more_colors_[kColorOmniboxTextDimmed] = Dimmed(text, list);
    SetColor(TP::COLOR_OMNIBOX_BACKGROUND, list);
  }
  if (const auto highlight = given("popup_highlight")) {
    const SkColor selected =
        color_utils::GetResultingPaintColor(*highlight, list);
    more_colors_[kColorOmniboxResultsBackgroundSelected] = selected;
    more_colors_[kColorOmniboxResultsTextSelected] =
        text_on("popup_highlight_text", selected);
  }
  if (const auto highlight = given("toolbar_field_highlight")) {
    const SkColor selected =
        color_utils::GetResultingPaintColor(*highlight, list);
    more_colors_[kColorOmniboxSelectionBackground] = selected;
    more_colors_[kColorOmniboxSelectionForeground] =
        text_on("toolbar_field_highlight_text", selected);
  }

  if (const auto popup_given = given("popup")) {
    const SkColor popup =
        color_utils::GetResultingPaintColor(*popup_given, toolbar);
    const SkColor text = text_on("popup_text", popup);
    for (const auto& color : kMenuColors) {
      more_colors_[color.id] = color_utils::AlphaBlend(text, popup, color.text);
    }
    for (const ui::ColorId id :
         {ui::kColorBubbleBackground, ui::kColorDialogBackground,
          ui::kColorDropdownBackground}) {
      backgrounds_[id] = popup;
    }
  }
  if (const auto sidebar = given("sidebar")) {
    for (const ui::ColorId id :
         {kColorSidePanelContentBackground, kColorSidePanelCardBackground}) {
      backgrounds_[id] = color_utils::GetResultingPaintColor(*sidebar, toolbar);
    }
  }
  sidebar_text_ = given("sidebar_text");

  if (const auto ntp = given("ntp_background")) {
    const SkColor color = SkColorSetA(*ntp, SK_AlphaOPAQUE);
    SetColor(TP::COLOR_NTP_BACKGROUND, color);
    const SkColor text =
        given("ntp_text").value_or(color_utils::GetColorWithMaxContrast(color));
    SetColor(TP::COLOR_NTP_TEXT, text);
    // The shortcuts' titles, which Chromium gives a dark or light mode colour.
    more_colors_[kColorNewTabPageMostVisitedForeground] = text;
  }

  for (const auto& plain : kPlainColors) {
    if (const auto color = given(plain.name)) {
      for (const ui::ColorId id : plain.ids) {
        more_colors_[id] = *color;
      }
    }
  }

  SetFrameAndToolbarRelatedColors();
}

FirefoxThemeSupplier::~FirefoxThemeSupplier() = default;

// A window's frame. It draws rather than keep a bitmap, since every size of a
// window has another one.
class FirefoxThemeSupplier::FrameImageSource : public gfx::CanvasImageSource {
 public:
  FrameImageSource(scoped_refptr<const FirefoxThemeSupplier> supplier,
                   SkColor color,
                   int width,
                   int box_height)
      : CanvasImageSource(gfx::Size(width, kTop + box_height)),
        supplier_(std::move(supplier)),
        color_(color) {}

  // CanvasImageSource:
  void Draw(gfx::Canvas* canvas) override {
    const gfx::Rect box(0, kTop, size().width(), size().height() - kTop);
    canvas->FillRect(gfx::Rect(size()), color_);
    supplier_->PaintImages(*canvas, box);
    // Whatever frame a window has above the box mirrors the box, as Chromium
    // mirrors a frame image at its bottom.
    canvas->Save();
    canvas->ClipRect(gfx::Rect(size().width(), kTop));
    canvas->Translate(gfx::Vector2d(0, 2 * kTop));
    canvas->Scale(1, -1);
    supplier_->PaintImages(*canvas, box);
    canvas->Restore();
  }

 private:
  // Where Chromium has the top of the window's contents in a frame image.
  static constexpr int kTop = TP::kFrameHeightAboveTabs;

  const scoped_refptr<const FirefoxThemeSupplier> supplier_;
  const SkColor color_;
};

void FirefoxThemeSupplier::SetImages(const base::DictValue& details,
                                     std::vector<FirefoxThemeImage> images) {
  image_values_ = ImageValues(details);
  images_ = std::move(images);
  images_on_toolbars_ = ImagesOnToolbars(details);

  // Firefox makes one CSS background of the images, with theme_frame at the
  // right top and Firefox's defaults for the others. CSS starts a list again
  // that is shorter than the images'.
  const base::DictValue* properties = details.FindDict("properties");
  const bool has_frame = !image_values_[0].is_none();
  const auto css_list = [&](const char* name, const char* standard) {
    std::vector<std::string> list =
        Strings(properties ? properties->FindList(name) : nullptr);
    if (list.empty()) {
      list.push_back(standard);
    }
    if (has_frame) {
      list.insert(list.begin(), standard);
    }
    return list;
  };
  const std::vector<std::string> alignments =
      css_list("additional_backgrounds_alignment", "right top");
  const std::vector<std::string> tilings =
      css_list("additional_backgrounds_tiling", "no-repeat");
  const std::vector<std::string> sizes =
      css_list("additional_backgrounds_size", "auto");
  placements_.clear();
  for (size_t i = 0; i < images_.size(); ++i) {
    // Without theme_frame, the lists are of the images after its place.
    const size_t place = has_frame || i == 0 ? i : i - 1;
    const std::string& alignment = alignments[place % alignments.size()];
    const std::string& tiling = tilings[place % tilings.size()];
    const auto fraction = [&alignment](const char* start, const char* end) {
      return alignment.contains(start) ? 0.f
             : alignment.contains(end) ? 1.f
                                       : 0.5f;
    };
    placements_.push_back(
        {.x = fraction("left", "right"),
         .y = fraction("top", "bottom"),
         .repeat_x = tiling == "repeat" || tiling == "repeat-x",
         .repeat_y = tiling == "repeat" || tiling == "repeat-y",
         .fills = image_values_[i].is_dict(),
         .size = sizes[place % sizes.size()]});
  }
}

// static
base::ListValue FirefoxThemeSupplier::ImageValues(
    const base::DictValue& details) {
  base::ListValue values;
  const base::DictValue* images = details.FindDict("images");
  if (!images) {
    return values;
  }
  // Some add-ons give an empty string for no image.
  const base::Value* frame = images->Find("theme_frame");
  if (frame && (frame->is_none() ||
                (frame->is_string() && frame->GetString().empty()))) {
    frame = nullptr;
  }
  const base::ListValue* more = images->FindList("additional_backgrounds");
  const bool has_more = more && !more->empty();
  if (frame || has_more) {
    values.Append(frame ? frame->Clone() : base::Value());
  }
  if (has_more) {
    // Firefox's schema allows as many.
    constexpr size_t kMaxMore = 15;
    for (const base::Value& value : *more) {
      if (values.size() <= kMaxMore) {
        values.Append(value.Clone());
      }
    }
  }
  return values;
}

// static
bool FirefoxThemeSupplier::ImagesOnToolbars(const base::DictValue& details) {
  const base::DictValue* properties = details.FindDict("properties");
  if (!properties) {
    return false;
  }
  const std::string* area = properties->FindString("backgrounds_area");
  if (area && *area != "auto") {
    return *area == "top_toolbars";
  }
  // Firefox's rule: images that are aligned to a height.
  return std::ranges::any_of(
      Strings(properties->FindList("additional_backgrounds_alignment")),
      [](const std::string& alignment) {
        const auto words = base::SplitString(
            alignment, " ", base::TRIM_WHITESPACE, base::SPLIT_WANT_NONEMPTY);
        return !words.empty() &&
               (words.back() == "bottom" || words.back() == "center");
      });
}

int FirefoxThemeSupplier::BoxHeight(const FirefoxThemeArea& area) const {
  return images_on_toolbars_ ? area.toolbars_bottom : area.window.height();
}

gfx::ImageSkia FirefoxThemeSupplier::FrameImage(
    int id,
    const FirefoxThemeArea& area) const {
  return gfx::CanvasImageSource::MakeImageSkia<FrameImageSource>(
      base::WrapRefCounted(this),
      colors_.at(id == IDR_THEME_FRAME ? TP::COLOR_FRAME_ACTIVE
                                       : TP::COLOR_FRAME_INACTIVE),
      area.window.width(), BoxHeight(area));
}

bool FirefoxThemeSupplier::ShowsImagesBehind(FirefoxThemePart part) const {
  return !images_.empty() && translucent_.contains(part);
}

void FirefoxThemeSupplier::PaintBehind(gfx::Canvas& canvas,
                                       FirefoxThemePart part,
                                       const gfx::Rect& rect,
                                       const FirefoxThemeArea& area) const {
  canvas.FillRect(rect, colors_.at(TP::COLOR_FRAME_ACTIVE));
  canvas.Save();
  canvas.ClipRect(rect);
  PaintImages(canvas, gfx::Rect(area.window.width(), BoxHeight(area)));
  canvas.Restore();
  canvas.FillRect(rect, translucent_.at(part));
}

// static
gfx::SizeF FirefoxThemeSupplier::ShownSize(const FirefoxThemeImage& image,
                                           const Placement& placement,
                                           const gfx::Rect& box) {
  // CSS's background-size.
  const std::vector<std::string_view> words = base::SplitStringPiece(
      placement.size, " ", base::TRIM_WHITESPACE, base::SPLIT_WANT_NONEMPTY);
  const std::optional<float> width =
      words.empty() ? std::nullopt : CssLength(words[0], box.width());
  const std::optional<float> height =
      words.size() < 2 ? std::nullopt : CssLength(words[1], box.height());
  if (placement.fills) {
    return gfx::SizeF(width.value_or(box.width()),
                      height.value_or(box.height()));
  }
  gfx::SizeF size(image.image.size());
  if (width || height) {
    const float ratio = size.width() / size.height();
    return gfx::SizeF(width ? *width : *height * ratio,
                      height ? *height : *width / ratio);
  }
  const float scale_x = box.width() / size.width();
  const float scale_y = box.height() / size.height();
  if (placement.size == "cover") {
    size.Scale(std::max(scale_x, scale_y));
  } else if (image.fits || placement.size == "contain") {
    size.Scale(std::min(scale_x, scale_y));
  }
  return size;
}

void FirefoxThemeSupplier::PaintImages(gfx::Canvas& canvas,
                                       const gfx::Rect& box) const {
  canvas.Save();
  canvas.ClipRect(box);
  for (size_t i = images_.size(); i-- > 0;) {
    const gfx::ImageSkia& image = images_[i].image;
    const Placement& placement = placements_[i];
    if (image.isNull()) {
      continue;
    }
    const gfx::SizeF size = ShownSize(images_[i], placement, box);
    if (size.IsEmpty()) {
      continue;
    }
    const gfx::Point origin(
        box.x() + base::ClampRound((box.width() - size.width()) * placement.x),
        box.y() +
            base::ClampRound((box.height() - size.height()) * placement.y));
    cc::PaintFlags flags;
    flags.setFilterQuality(cc::PaintFlags::FilterQuality::kLow);
    if (!canvas.InitPaintFlagsForTiling(
            image, 0, 0, size.width() / image.width(),
            size.height() / image.height(), origin.x(), origin.y(),
            placement.repeat_x ? SkTileMode::kRepeat : SkTileMode::kClamp,
            placement.repeat_y ? SkTileMode::kRepeat : SkTileMode::kClamp,
            &flags)) {
      continue;
    }
    // The shader has no end, so the area ends it.
    gfx::Rect area(origin, gfx::ToRoundedSize(size));
    if (placement.repeat_x) {
      area.set_x(box.x());
      area.set_width(box.width());
    }
    if (placement.repeat_y) {
      area.set_y(box.y());
      area.set_height(box.height());
    }
    canvas.DrawRect(area, flags);
  }
  canvas.Restore();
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
  // The frame's image depends on the window, so WindowProvider gives it.
  if (id != IDR_THEME_TAB_BACKGROUND &&
      id != IDR_THEME_TAB_BACKGROUND_INACTIVE) {
    return gfx::Image();
  }
  // With a frame image, Chromium paints an image in background tabs. A clear
  // one shows the frame behind them, as in Firefox.
  static const base::NoDestructor<gfx::Image> clear([] {
    SkBitmap bitmap;
    bitmap.allocN32Pixels(1, 1);
    bitmap.eraseColor(SK_ColorTRANSPARENT);
    bitmap.setImmutable();
    return gfx::Image::CreateFrom1xBitmap(bitmap);
  }());
  return *clear;
}

bool FirefoxThemeSupplier::HasCustomImage(int id) const {
  return !images_.empty() &&
         (id == IDR_THEME_FRAME || id == IDR_THEME_FRAME_INACTIVE ||
          id == IDR_THEME_TAB_BACKGROUND ||
          id == IDR_THEME_TAB_BACKGROUND_INACTIVE);
}

void FirefoxThemeSupplier::AddColorMixers(
    ui::ColorProvider* provider,
    const ui::ColorProviderKey& key) const {
  CustomThemeSupplier::AddColorMixers(provider, key);
  ui::ColorMixer& mixer = provider->AddMixer();
  for (const auto& [id, color] : more_colors_) {
    mixer[id] = {color};
  }
  // Chromium takes the selected row's colour from the menus', which may be this
  // theme's while the list around it has the browser's.
  mixer[ui::kColorDropdownBackgroundSelected] = ui::GetResultingPaintColor(
      ui::kColorSysStateHoverOnSubtle, ui::kColorDropdownBackground);
  for (const auto& [id, color] : backgrounds_) {
    mixer[id] = WhereReadable(color);
  }
  if (sidebar_text_) {
    for (const auto& [id, alpha] :
         {std::pair(kColorSidePanelCardPrimaryForeground, kText),
          std::pair(kColorSidePanelCardSecondaryForeground, kSubtleText)}) {
      mixer[id] = WhereReadableOn(SkColorSetA(*sidebar_text_, alpha),
                                  kColorSidePanelContentBackground);
    }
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
    : public ui::ThemeProvider,
      public BrowserThemeProviderDelegate {
 public:
  WindowProvider(const FirefoxWindowThemes& themes,
                 Profile& profile,
                 int window_id)
      : themes_(themes),
        profile_(profile),
        window_id_(window_id),
        provider_(ThemeService::CreateBoundThemeProvider(&profile, this)) {}
  ~WindowProvider() override = default;

  // ui::ThemeProvider:
  color_utils::HSL GetTint(int id) const override {
    return provider_->GetTint(id);
  }
  int GetDisplayProperty(int id) const override {
    return provider_->GetDisplayProperty(id);
  }
  gfx::ImageSkia* GetImageSkiaNamed(int id) const override {
    const FirefoxWindowTheme* theme = themes_->FindShown(window_id_);
    if (!theme || (id != IDR_THEME_FRAME && id != IDR_THEME_FRAME_INACTIVE) ||
        !theme->supplier->HasCustomImage(id)) {
      return provider_->GetImageSkiaNamed(id);
    }
    FirefoxThemeArea area;
    BrowserWindowInterface* window =
        GlobalBrowserCollection::GetInstance()->FindBrowserWithID(
            SessionID::FromSerializedValue(window_id_));
    if (const views::View* contents = window ? Contents(*window) : nullptr) {
      area = Measure(*contents);
    }
    // The last one again while nothing changes: several views paint it.
    Frame& frame = frames_[id];
    if (frame.supplier != theme->supplier || frame.area != area) {
      frame = {theme->supplier, area, theme->supplier->FrameImage(id, area)};
    }
    return &frame.image;
  }
  bool ShouldUseNativeFrame() const override {
    return provider_->ShouldUseNativeFrame();
  }
  bool HasCustomImage(int id) const override {
    return provider_->HasCustomImage(id);
  }
  scoped_refptr<base::RefCountedMemory> GetRawData(
      int id,
      ui::ResourceScaleFactor scale_factor) const override {
    return provider_->GetRawData(id, scale_factor);
  }

  // BrowserThemeProviderDelegate:
  CustomThemeSupplier* GetThemeSupplier() const override {
    const FirefoxWindowTheme* theme = themes_->FindShown(window_id_);
    return theme ? theme->supplier.get() : OwnTheme().GetThemeSupplier();
  }
  bool ShouldUseCustomFrame() const override {
    return themes_->FindShown(window_id_) || OwnTheme().ShouldUseCustomFrame();
  }

  // Whether the area isn't what it was at the last call.
  bool UpdateArea(const FirefoxThemeArea& area) {
    return std::exchange(area_, area) != area;
  }

  // Frees the frame's images, which are as large as the window was, once the
  // window has closed.
  void ForgetClosedWindow() {
    if (!GlobalBrowserCollection::GetInstance()->FindBrowserWithID(
            SessionID::FromSerializedValue(window_id_))) {
      frames_.clear();
    }
  }

 private:
  struct Frame {
    scoped_refptr<FirefoxThemeSupplier> supplier;
    FirefoxThemeArea area;
    gfx::ImageSkia image;
  };

  const BrowserThemeProviderDelegate& OwnTheme() const {
    return *ThemeServiceFactory::GetForProfile(&*profile_);
  }

  const raw_ref<const FirefoxWindowThemes> themes_;
  const raw_ref<Profile> profile_;
  const int window_id_;
  const std::unique_ptr<ui::ThemeProvider> provider_;
  // By the image's ID.
  mutable std::map<int, Frame> frames_;
  FirefoxThemeArea area_;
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
    for (const auto& [id, other] : themes->providers_) {
      if (other) {
        other->ForgetClosedWindow();
      }
    }
    provider = std::make_unique<WindowProvider>(*themes, *window.GetProfile(),
                                                window_id);
  }
  return provider.get();
}

// static
bool FirefoxWindowThemes::PaintBehind(gfx::Canvas& canvas,
                                      const views::View& view,
                                      FirefoxThemePart part,
                                      const BrowserWindowInterface& window) {
  const FirefoxWindowTheme* theme = Shown(window);
  if (!theme || !theme->supplier->ShowsImagesBehind(part)) {
    return false;
  }
  const views::View* contents = Contents(window);
  if (!contents || !contents->Contains(&view)) {
    return false;
  }
  const FirefoxThemeArea area = Measure(*contents);
  const gfx::Rect all =
      views::View::ConvertRectToTarget(&view, contents, view.GetLocalBounds());
  // Around the page and its side panels, the colour is plain.
  gfx::Rect toolbars = all;
  toolbars.Intersect(gfx::Rect(area.window.width(), area.toolbars_bottom));
  if (toolbars.IsEmpty()) {
    return false;
  }
  canvas.Save();
  canvas.Translate(-all.OffsetFromOrigin());
  canvas.FillRect(all, view.GetColorProvider()->GetColor(kColorToolbar));
  theme->supplier->PaintBehind(canvas, part, toolbars, area);
  canvas.Restore();
  return true;
}

// static
void FirefoxWindowThemes::OnLayout(const BrowserWindowInterface& window) {
  const FirefoxWindowTheme* theme = Shown(window);
  views::View* contents =
      theme && !theme->supplier->images().empty() ? Contents(window) : nullptr;
  if (!contents) {
    return;
  }
  const auto& providers = ThemesFor(window)->providers_;
  const auto provider = providers.find(window.GetSessionID().id());
  const FirefoxThemeArea area = Measure(*contents);
  if (provider != providers.end() && provider->second->UpdateArea(area)) {
    contents->SchedulePaintInRect(
        gfx::Rect(area.window.width(), area.toolbars_bottom));
  }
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
