// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/theme/theme_api.h"

#include <algorithm>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "base/containers/span.h"
#include "base/containers/to_vector.h"
#include "base/location.h"
#include "base/no_destructor.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/stringprintf.h"
#include "base/task/single_thread_task_runner.h"
#include "base/values.h"
#include "build/build_config.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/themes/theme_service_factory.h"
#include "extensions/browser/event_router.h"
#include "extensions/browser/event_router_factory.h"
#include "extensions/browser/extension_event_histogram_value.h"
#include "extensions/browser/extensions_browser_client.h"
#include "extensions/common/event_args.h"

#if !BUILDFLAG(IS_ANDROID)
#include "base/barrier_callback.h"
#include "base/base64.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/logging.h"
#include "base/strings/escape.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/strings/string_view_util.h"
#include "base/task/thread_pool.h"
#include "chrome/browser/extensions/chrome_extension_function_details.h"
#include "chrome/browser/extensions/extension_tab_util.h"
#include "chrome/browser/extensions/window_controller.h"
#include "chrome/browser/ui/browser_window.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/global_browser_collection.h"
#include "chrome/browser/ui/browser_window_theme_observer/browser_window_theme_observer.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/grit/theme_resources.h"
#include "components/sessions/core/session_id.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/web_contents.h"
#include "content/public/common/color_parser.h"
#include "extensions/browser/extension_registry_factory.h"
#include "extensions/browser/extension_util.h"
#include "extensions/browser/firefox_svg_images.h"
#include "extensions/browser/image_loader.h"
#include "extensions/common/extension.h"
#include "extensions/common/extension_resource.h"
#include "extensions/common/file_util.h"
#include "extensions/common/firefox_theme.h"
#include "extensions/common/manifest.h"
#include "net/base/data_url.h"
#include "services/data_decoder/public/cpp/decode_image.h"
#include "third_party/blink/public/mojom/devtools/console_message.mojom.h"
#include "third_party/re2/src/re2/re2.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/color/color_provider_manager.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/geometry/size_conversions.h"
#include "ui/gfx/geometry/size_f.h"
#include "ui/gfx/image/image_skia.h"
#include "url/gurl.h"
#endif

#if BUILDFLAG(IS_LINUX)
#include "ui/linux/linux_ui.h"
#endif

namespace extensions {

namespace {

constexpr char kOnUpdated[] = "theme.onUpdated";

#if !BUILDFLAG(IS_ANDROID)

// Firefox's theme keys and the browser colours closest to each.
struct FirefoxColor {
  const char* name;
  ui::ColorId id;
};
constexpr FirefoxColor kFirefoxColors[] = {
    {"frame", ui::kColorFrameActive},
    {"frame_inactive", ui::kColorFrameInactive},
    {"tab_background_text", kColorTabForegroundInactiveFrameActive},
    {"tab_background_separator", kColorTabDividerFrameActive},
    {"tab_selected", kColorTabBackgroundActiveFrameActive},
    {"tab_text", kColorTabForegroundActiveFrameActive},
    {"toolbar", kColorToolbar},
    {"toolbar_text", kColorToolbarText},
    {"toolbar_top_separator", kColorToolbarTopSeparatorFrameActive},
    {"icons", kColorToolbarButtonIcon},
    {"toolbar_field", kColorLocationBarBackground},
    {"toolbar_field_text", kColorOmniboxText},
    {"toolbar_field_border", kColorLocationBarBorder},
    {"popup", kColorOmniboxResultsBackground},
    {"popup_text", kColorOmniboxText},
    {"popup_highlight", kColorOmniboxResultsBackgroundSelected},
    {"popup_highlight_text", kColorOmniboxResultsTextSelected},
    {"sidebar", kColorSidePanelBackground},
    {"ntp_background", kColorNewTabPageBackground},
    {"ntp_text", kColorNewTabPageText},
};

// A colour as CSS: #rrggbb, or rgba() when it isn't opaque.
std::string CssColor(SkColor color) {
  if (SkColorGetA(color) == SK_AlphaOPAQUE) {
    return base::StringPrintf("#%02x%02x%02x", SkColorGetR(color),
                              SkColorGetG(color), SkColorGetB(color));
  }
  return base::StringPrintf("rgba(%d, %d, %d, %.3g)", SkColorGetR(color),
                            SkColorGetG(color), SkColorGetB(color),
                            SkColorGetA(color) / 255.0);
}

// The profile's last focused window, an incognito one too when the add-on may
// see it.
BrowserWindowInterface* LastActiveWindow(Profile& profile,
                                         bool include_incognito) {
  BrowserWindowInterface* found = nullptr;
  GlobalBrowserCollection::GetInstance()->ForEach(
      [&](BrowserWindowInterface* window) {
        const bool seen = include_incognito
                              ? profile.IsSameOrParent(window->GetProfile())
                              : window->GetProfile() == &profile;
        if (!seen) {
          return true;
        }
        found = window;
        return false;
      },
      BrowserCollection::Order::kActivation);
  return found;
}

// The colours of a window's theme, as its tabs get them; null, as in Firefox's
// empty theme, without a window or a tab.
base::Value Colors(BrowserWindowInterface* window) {
  if (!window || !window->GetActiveTabInterface()) {
    return base::Value();
  }
  base::DictValue colors;
  const ui::ColorProvider& provider =
      window->GetActiveTabInterface()->GetContents()->GetColorProvider();
  for (const FirefoxColor& color : kFirefoxColors) {
    colors.Set(color.name, CssColor(provider.GetColor(color.id)));
  }
  return base::Value(std::move(colors));
}

// A colour of a theme: CSS, or red, green, blue and maybe alpha (0 to 1) as
// numbers. Null for one that can't be read, and for the empty strings and nulls
// that some add-ons give for a colour they leave alone.
std::optional<SkColor> ParseColor(const base::Value& value) {
  if (const std::string* css = value.GetIfString()) {
    // The one CSS name that Chromium's parser lacks.
    if (base::EqualsCaseInsensitiveASCII(*css, "transparent")) {
      return SK_ColorTRANSPARENT;
    }
    SkColor color;
    return content::ParseCssColorString(*css, &color)
               ? std::make_optional(color)
               : std::nullopt;
  }
  const base::ListValue* list = value.GetIfList();
  if (!list || (list->size() != 3 && list->size() != 4)) {
    return std::nullopt;
  }
  std::vector<double> parts;
  for (const base::Value& part : *list) {
    if (!part.is_double() && !part.is_int()) {
      return std::nullopt;
    }
    parts.push_back(part.GetDouble());
  }
  const double alpha = parts.size() == 4 ? parts[3] : 1;
  return SkColorSetARGB(base::ClampRound<SkAlpha>(alpha * 255),
                        base::ClampRound<uint8_t>(parts[0]),
                        base::ClampRound<uint8_t>(parts[1]),
                        base::ClampRound<uint8_t>(parts[2]));
}

// Firefox gives a theme's images back as URLs.
void ResolveImage(const Extension& extension, base::Value& image) {
  if (image.is_list()) {
    for (base::Value& entry : image.GetList()) {
      ResolveImage(extension, entry);
    }
  } else if (image.is_string() && !image.GetString().empty() &&
             !base::StartsWith(image.GetString(), "data:")) {
    image =
        base::Value(extension.ResolveExtensionURL(image.GetString()).spec());
  }
}

// Dark or light, for the pages and the browser's own surfaces alike, which
// share one in Chromium. Null for Firefox's "auto" and "system": a dark toolbar
// alone doesn't make Firefox's pages dark.
std::optional<ui::ColorProviderKey::ColorMode> ColorMode(
    const base::DictValue& details) {
  const base::DictValue* properties = details.FindDict("properties");
  if (!properties) {
    return std::nullopt;
  }
  for (const char* name : {"content_color_scheme", "color_scheme"}) {
    const std::string* scheme = properties->FindString(name);
    if (scheme && *scheme == "dark") {
      return ui::ColorProviderKey::ColorMode::kDark;
    }
    if (scheme && *scheme == "light") {
      return ui::ColorProviderKey::ColorMode::kLight;
    }
  }
  return std::nullopt;
}

// The keys that Firefox knows in each part of a theme
// (LightweightThemeManager.sys.mjs).
constexpr std::string_view kKnownColors[] = {
    "frame",
    "frame_inactive",
    "tab_background_text",
    "toolbar",
    "toolbar_text",
    "bookmark_text",
    "icons",
    "icons_attention",
    "tab_background_separator",
    "tab_loading",
    "tab_text",
    "tab_line",
    "tab_selected",
    "toolbar_field",
    "toolbar_field_text",
    "toolbar_field_border",
    "toolbar_field_focus",
    "toolbar_field_text_focus",
    "toolbar_field_border_focus",
    "toolbar_top_separator",
    "toolbar_bottom_separator",
    "toolbar_vertical_separator",
    "button_background_hover",
    "button_background_active",
    "popup",
    "popup_text",
    "popup_border",
    "popup_highlight",
    "popup_highlight_text",
    "ntp_background",
    "ntp_card_background",
    "ntp_text",
    "sidebar",
    "sidebar_border",
    "sidebar_text",
    "sidebar_highlight",
    "sidebar_highlight_text",
    "toolbar_field_highlight",
    "toolbar_field_highlight_text",
};
constexpr std::string_view kKnownImages[] = {"additional_backgrounds",
                                             "theme_frame"};
constexpr std::string_view kBackgroundLists[] = {
    "additional_backgrounds_alignment", "additional_backgrounds_tiling",
    "additional_backgrounds_size"};
constexpr std::string_view kKnownProperties[] = {
    "backgrounds_area", "color_scheme", "content_color_scheme"};

// Firefox's warnings of a theme: its unknown keys, and lists that don't fit the
// images they are for.
std::vector<std::string> Warnings(const base::DictValue& details) {
  std::vector<std::string> warnings;
  const base::DictValue* images = details.FindDict("images");
  const base::ListValue* backgrounds =
      images ? images->FindList("additional_backgrounds") : nullptr;
  const size_t count = backgrounds ? backgrounds->size() : 0;
  const auto check = [&](const char* part,
                         base::span<const std::string_view> known) {
    const base::DictValue* keys = details.FindDict(part);
    if (!keys) {
      return;
    }
    for (const auto [key, value] : *keys) {
      if (value.is_none() || (value.is_string() && value.GetString().empty()) ||
          std::ranges::contains(known, key)) {
        continue;
      }
      if (std::string_view(part) != "properties" ||
          !std::ranges::contains(kBackgroundLists, key)) {
        warnings.push_back(base::StrCat(
            {"Unrecognized theme property found: ", part, ".", key}));
      } else if (count == 0) {
        warnings.push_back(base::StrCat(
            {"The '", key,
             "' property takes effect only when one or more additional "
             "background images are specified using the "
             "'additional_backgrounds' property."}));
      } else if (value.is_list() && value.GetList().size() != count) {
        warnings.push_back(base::StrCat(
            {"The amount of values specified for '", key, "' (",
             base::NumberToString(value.GetList().size()),
             ") is not equal to the amount of additional background images (",
             base::NumberToString(count),
             "), which may lead to unexpected results."}));
      }
    }
  };
  check("images", kKnownImages);
  check("colors", kKnownColors);
  check("properties", kKnownProperties);
  return warnings;
}

// Makes `details` as Firefox gives them back: with null for what the add-on
// left out, and images as URLs.
void CompleteDetails(const Extension& extension, base::DictValue& details) {
  for (const char* part : {"colors", "images", "properties"}) {
    if (!details.Find(part)) {
      details.Set(part, base::Value());
    }
  }
  if (base::DictValue* images = details.FindDict("images")) {
    for (auto [name, image] : *images) {
      ResolveImage(extension, image);
    }
  }
}

// The bytes of an image that ResolveImage() left, empty for none.
std::vector<uint8_t> ReadImage(const GURL& url, const base::FilePath& root) {
  if (url.SchemeIs(url::kDataScheme)) {
    std::string mime_type;
    std::string charset;
    std::string data;
    if (!net::DataURL::Parse(url, &mime_type, &charset, &data)) {
      return {};
    }
    return base::ToVector(base::as_byte_span(data));
  }
  const base::FilePath path = ExtensionResource::GetFilePath(
      root, file_util::ExtensionURLToRelativeFilePath(url),
      ExtensionResource::SYMLINKS_MUST_RESOLVE_WITHIN_ROOT);
  return path.empty()
             ? std::vector<uint8_t>()
             : base::ReadFileToBytes(path).value_or(std::vector<uint8_t>());
}

// Whether the image that ResolveImage() left is an SVG, which data_decoder
// can't decode.
bool IsSvg(const GURL& url) {
  return url.SchemeIs(url::kDataScheme)
             ? base::StartsWith(url.GetContent(), "image/svg+xml",
                                base::CompareCase::INSENSITIVE_ASCII)
             : base::EndsWith(url.path(), ".svg",
                              base::CompareCase::INSENSITIVE_ASCII);
}

// What an image without a size of its own is drawn for, to be scaled to the
// window: a large window's contents, or its toolbars.
gfx::Size NominalBox(bool on_toolbars) {
  return gfx::Size(2560, on_toolbars ? 96 : 1440);
}

// An image of a CSS gradient of Firefox's schema: {"linear-gradient": "to
// right, red, blue"}. Empty for anything else. The hidden page that draws SVG
// files draws it too, since it takes a CSS parser.
GURL GradientUrl(const base::DictValue& gradient, const gfx::Size& size) {
  constexpr const char* kNames[] = {"linear-gradient",
                                    "radial-gradient",
                                    "conic-gradient",
                                    "repeating-linear-gradient",
                                    "repeating-radial-gradient",
                                    "repeating-conic-gradient"};
  for (const char* name : kNames) {
    const std::string* arguments = gradient.FindString(name);
    if (!arguments) {
      continue;
    }
    const std::string svg =
        base::StrCat({"<svg xmlns='http://www.w3.org/2000/svg' width='",
                      base::NumberToString(size.width()), "' height='",
                      base::NumberToString(size.height()),
                      "' style='background-image:", name, "(",
                      base::EscapeForHTML(*arguments), ")'/>"});
    return GURL(
        base::StrCat({"data:image/svg+xml;base64,", base::Base64Encode(svg)}));
  }
  return GURL();
}

// The largest size in `box` with the aspect ratio of an SVG's viewBox, empty
// without one.
gfx::Size ViewBoxSize(const std::vector<uint8_t>& svg, const gfx::Size& box) {
  static const base::NoDestructor<re2::RE2> kViewBox(
      R"(<svg\b[^>]*\sviewBox\s*=\s*["']([^"']+)["'])");
  std::string value;
  if (!re2::RE2::PartialMatch(base::as_string_view(svg), *kViewBox, &value)) {
    return gfx::Size();
  }
  const std::vector<std::string_view> parts = base::SplitStringPiece(
      value, ", \t\r\n", base::TRIM_WHITESPACE, base::SPLIT_WANT_NONEMPTY);
  double width = 0;
  double height = 0;
  if (parts.size() != 4 || !base::StringToDouble(parts[2], &width) ||
      !base::StringToDouble(parts[3], &height) || width <= 0 || height <= 0) {
    return gfx::Size();
  }
  const double scale = std::min(box.width() / width, box.height() / height);
  return gfx::ToFlooredSize(gfx::SizeF(width * scale, height * scale));
}

BrowserWindowInterface* FindWindow(int window_id) {
  return GlobalBrowserCollection::GetInstance()->FindBrowserWithID(
      SessionID::FromSerializedValue(window_id));
}

// The add-on's theme of `window`, or of all windows when it is null; null for
// none.
const FirefoxWindowTheme* AddOnTheme(Profile& profile,
                                     BrowserWindowInterface* window) {
  return FirefoxWindowThemes::Get(profile).Find(
      window ? std::make_optional(ExtensionTabUtil::GetWindowId(window))
             : std::nullopt);
}

#endif  // !BUILDFLAG(IS_ANDROID)

// The browser's theme as Firefox's. Its images and properties are null, as in
// Firefox's empty theme: a Chromium theme's images are its own, and it has no
// properties.
base::DictValue Theme(base::Value colors) {
  return base::DictValue()
      .Set("colors", std::move(colors))
      .Set("images", base::Value())
      .Set("properties", base::Value());
}

#if !BUILDFLAG(IS_ANDROID)
// The theme of a window: what an add-on gave, or else the browser's.
base::DictValue ThemeOf(Profile& profile, BrowserWindowInterface* window) {
  const FirefoxWindowTheme* theme = AddOnTheme(profile, window);
  return theme ? theme->details.Clone() : Theme(Colors(window));
}

// The browser's theme as a window shows it.
struct WindowTheme {
  // Null without a window, and for one with an add-on's theme.
  std::optional<base::DictValue> theme;
  // Since the last time.
  bool changed = false;
};

// The browser's theme of `window`, which becomes `last`.
WindowTheme TakeTheme(Profile& profile,
                      BrowserWindowInterface* window,
                      std::optional<base::DictValue>& last) {
  if (!window || AddOnTheme(profile, window)) {
    return WindowTheme();
  }
  base::DictValue theme = Theme(Colors(window));
  const bool changed = theme != last;
  last = theme.Clone();
  return WindowTheme{std::move(theme), changed};
}

// Event::WillDispatchCallback: gives the listener the theme that its
// getCurrent() gives, of the last focused regular or incognito window. A
// listener with a regular window gets no event when only the incognito
// window's theme changed.
bool GiveTheme(const WindowTheme& regular,
               const WindowTheme& incognito,
               content::BrowserContext* context,
               mojom::ContextType context_type,
               const Extension* extension,
               const base::DictValue* listener_filter,
               std::optional<base::ListValue>& event_args_out,
               mojom::EventFilteringInfoPtr& event_filtering_info_out,
               bool* dispatch_separate_event_out) {
  BrowserWindowInterface* window = LastActiveWindow(
      *Profile::FromBrowserContext(context),
      extension && util::CanCrossIncognito(extension, context));
  const bool is_incognito = window && window->GetProfile()->IsOffTheRecord();
  const WindowTheme& shown = is_incognito ? incognito : regular;
  if (!shown.theme || (!is_incognito && !shown.changed)) {
    return false;
  }
  event_args_out.emplace();
  event_args_out->Append(base::DictValue().Set("theme", shown.theme->Clone()));
  return true;
}

// The ID of the window that a function's optional first argument names, null
// without one. Sets `error` to Firefox's when there is no such window.
std::optional<int> WindowIdArgument(ExtensionFunction& function,
                                    const base::ListValue& args,
                                    std::string& error) {
  if (args.empty() || !args[0].is_int()) {
    return std::nullopt;
  }
  WindowController* controller = ExtensionTabUtil::GetControllerFromWindowID(
      ChromeExtensionFunctionDetails(&function), args[0].GetInt(), nullptr);
  if (!controller || !controller->GetBrowserWindowInterface()) {
    error = base::StringPrintf("Invalid window ID: %d", args[0].GetInt());
    return std::nullopt;
  }
  return controller->GetWindowId();
}
#endif  // !BUILDFLAG(IS_ANDROID)

}  // namespace

ThemeAPI::ThemeAPI(content::BrowserContext* context)
    : profile_(Profile::FromBrowserContext(context)) {
  observation_.Observe(ThemeServiceFactory::GetForProfile(profile_));
  native_theme_observation_.Observe(ui::NativeTheme::GetInstanceForNativeUi());
#if BUILDFLAG(IS_LINUX)
  ObserveLinuxTheme();
#endif
#if !BUILDFLAG(IS_ANDROID)
  registry_observation_.Observe(ExtensionRegistry::Get(profile_));
#endif
}

ThemeAPI::~ThemeAPI() = default;

// static
BrowserContextKeyedAPIFactory<ThemeAPI>* ThemeAPI::GetFactoryInstance() {
  static base::NoDestructor<BrowserContextKeyedAPIFactory<ThemeAPI>> factory;
  return factory.get();
}

void ThemeAPI::OnThemeChanged() {
#if BUILDFLAG(IS_LINUX)
  // The user may have turned the GTK or Qt theme on or off.
  ObserveLinuxTheme();
#endif
#if !BUILDFLAG(IS_ANDROID)
  UpdateOwnTheme();
#endif
  ScheduleOnUpdated();
}

void ThemeAPI::OnNativeThemeUpdated(ui::NativeTheme* observed_theme) {
#if !BUILDFLAG(IS_ANDROID)
  UpdateOwnTheme();
#endif
  ScheduleOnUpdated();
}

#if BUILDFLAG(IS_LINUX)
void ThemeAPI::ObserveLinuxTheme() {
  const ui::LinuxUiTheme* linux_ui_theme =
      ui::LinuxUiTheme::GetForProfile(profile_);
  ui::NativeTheme* theme =
      linux_ui_theme ? linux_ui_theme->GetNativeTheme() : nullptr;
  if (theme == linux_theme_observation_.GetSource()) {
    return;
  }
  linux_theme_observation_.Reset();
  if (theme && !native_theme_observation_.IsObservingSource(theme)) {
    linux_theme_observation_.Observe(theme);
  }
}
#endif

void ThemeAPI::ScheduleOnUpdated() {
  if (on_updated_scheduled_) {
    return;
  }
  on_updated_scheduled_ = true;
  base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE,
      base::BindOnce(&ThemeAPI::DispatchOnUpdated, weak_factory_.GetWeakPtr()));
}

void ThemeAPI::DispatchOnUpdated() {
  on_updated_scheduled_ = false;
  // Recorded with no listener too, so that a later change back to it fires.
#if BUILDFLAG(IS_ANDROID)
  base::DictValue theme = Theme(base::Value());
  if (theme == last_theme_) {
    return;
  }
  last_theme_ = theme.Clone();
  Event::WillDispatchCallback theme_for_listener;
#else
  // Each listener gets the theme that its getCurrent() gives: an incognito
  // window has colours of its own, which not every add-on may see.
  Profile* incognito =
      profile_->GetPrimaryOTRProfile(/*create_if_needed=*/false);
  WindowTheme regular = TakeTheme(
      *profile_, LastActiveWindow(*profile_, /*include_incognito=*/false),
      last_theme_);
  WindowTheme private_window = TakeTheme(
      *profile_,
      incognito ? LastActiveWindow(*incognito, /*include_incognito=*/false)
                : nullptr,
      last_incognito_theme_);
  // Firefox's event when the add-on's theme ends is the empty theme, for
  // every listener.
  base::DictValue theme;
  Event::WillDispatchCallback theme_for_listener;
  if (!std::exchange(own_theme_ended_, false)) {
    if (!regular.changed && !private_window.changed) {
      return;
    }
    theme_for_listener = base::BindRepeating(&GiveTheme, std::move(regular),
                                             std::move(private_window));
  }
#endif
  EventRouter* router = EventRouter::Get(profile_);
  if (!router || !router->HasEventListener(kOnUpdated)) {
    return;
  }
  base::ListValue args;
  args.Append(base::DictValue().Set("theme", std::move(theme)));
  // A stub histogram value: one of our own could clash with the upstreams'
  // additions to that enum, and UNKNOWN fails a DCHECK. Not restricted to the
  // regular profile, so that the incognito background of a split mode add-on
  // gets it too.
  auto event =
      std::make_unique<Event>(events::FOR_TEST, kOnUpdated,
                              base::MakeRefCounted<EventArgs>(std::move(args)));
  event->will_dispatch_callback = std::move(theme_for_listener);
  router->BroadcastEvent(std::move(event));
}

#if !BUILDFLAG(IS_ANDROID)

void ThemeAPI::Shutdown() {
  registry_observation_.Reset();
  native_theme_observation_.Reset();
#if BUILDFLAG(IS_LINUX)
  linux_theme_observation_.Reset();
#endif
  // Before ThemeService, which their providers use.
  FirefoxWindowThemes& themes = FirefoxWindowThemes::Get(*profile_);
  themes.own.reset();
  themes.for_all.reset();
  themes.by_window.clear();
}

void ThemeAPI::Update(const Extension& extension,
                      std::optional<int> window_id,
                      base::DictValue details) {
  CompleteDetails(extension, details);
  BrowserWindowInterface* window =
      window_id ? FindWindow(*window_id)
                : LastActiveWindow(*profile_, /*include_incognito=*/false);
  auto theme =
      std::make_unique<FirefoxWindowTheme>(extension.id(), details.Clone());
  const FirefoxWindowTheme* previous =
      AddOnTheme(*profile_, window_id ? window : nullptr);
  // The browser's own colours, which getCurrent() gave, stand for Firefox's
  // empty theme: Automatic Dark gives them back with another color_scheme, and
  // the browser's theme has its own colours for that.
  const base::Value& given = *details.Find("colors");
  const base::Value none;
  const scoped_refptr<FirefoxThemeSupplier> shown =
      previous ? previous->supplier : nullptr;
  const base::ListValue images = FirefoxThemeSupplier::ImageValues(details);
  if (shown && previous->details == theme->details &&
      shown->image_values() == images) {
    // The same theme again, which some add-ons give at every tab switch.
    theme->color_mode = previous->color_mode;
    theme->supplier = shown;
  } else {
    MakeLook(*theme, details, given == Colors(window) ? none : given,
             SkBitmap(), shown, extension.path());
  }

  ChangeThemes([&](FirefoxWindowThemes& themes) {
    if (window_id) {
      themes.by_window[*window_id] = std::move(theme);
    } else {
      // As in Firefox, a theme for all windows ends those of single windows,
      // also another add-on's.
      themes.by_window.clear();
      themes.for_all = std::move(theme);
    }
  });
  DispatchAddOnTheme(std::move(details), window_id);
}

void ThemeAPI::MakeLook(FirefoxWindowTheme& theme,
                        const base::DictValue& details,
                        const base::Value& colors,
                        const SkBitmap& frame_image,
                        scoped_refptr<FirefoxThemeSupplier> previous,
                        const base::FilePath& root) {
  theme.color_mode = ColorMode(details);
  std::map<std::string, SkColor> parsed;
  if (colors.is_dict()) {
    for (const auto [name, value] : colors.GetDict()) {
      if (const std::optional<SkColor> color = ParseColor(value)) {
        parsed[name] = *color;
      }
    }
  }
  const base::ListValue values = FirefoxThemeSupplier::ImageValues(details);
  if (parsed.empty() && values.empty()) {
    return;
  }
  theme.supplier = base::MakeRefCounted<FirefoxThemeSupplier>(parsed);
  if (values.empty()) {
    return;
  }
  // Not from a theme that still has the first image alone.
  if (previous && previous->image_values() == values &&
      std::ranges::none_of(previous->images(), [](const auto& image) {
        return image.image.isNull();
      })) {
    theme.supplier->SetImages(details, previous->images());
    return;
  }
  const bool on_toolbars = FirefoxThemeSupplier::ImagesOnToolbars(details);
  if (read_images_ && read_images_->values == values &&
      read_images_->on_toolbars == on_toolbars) {
    theme.supplier->SetImages(details, read_images_->images);
    return;
  }

  std::vector<FirefoxThemeImage> known(values.size());
  if (!frame_image.drawsNothing()) {
    known[0].image = gfx::ImageSkia::CreateFrom1xBitmap(frame_image);
    theme.supplier->SetImages(details, known);
    if (values.size() == 1) {
      return;
    }
  } else if (previous) {
    // The window keeps the last theme's look until the images are there, so
    // that it changes once, or else has the colours alone.
    theme.supplier = std::move(previous);
  }

  using Loaded = std::pair<size_t, FirefoxThemeImage>;
  const base::RepeatingCallback<void(Loaded)> on_loaded =
      base::BarrierCallback<Loaded>(
          values.size(),
          base::BindOnce(
              [](base::WeakPtr<ThemeAPI> api,
                 base::WeakPtr<FirefoxWindowTheme> theme,
                 scoped_refptr<FirefoxThemeSupplier> supplier,
                 base::DictValue details, bool on_toolbars,
                 std::vector<Loaded> loaded) {
                if (!api) {
                  return;
                }
                std::vector<FirefoxThemeImage> images(loaded.size());
                for (auto& [index, image] : loaded) {
                  images[index] = std::move(image);
                }
                // An image that is missing or can't be read is kept as that, or
                // each change of the theme would read them all again. An SVG or
                // a gradient may only have been too slow to draw, so the next
                // theme tries it again.
                base::ListValue values =
                    FirefoxThemeSupplier::ImageValues(details);
                bool retry = false;
                for (size_t i = 0; i < images.size(); ++i) {
                  retry |= images[i].image.isNull() &&
                           (values[i].is_dict() ||
                            (values[i].is_string() &&
                             IsSvg(GURL(values[i].GetString()))));
                }
                if (!retry) {
                  api->read_images_ = {std::move(values), on_toolbars, images};
                }
                if (!theme) {
                  // Another theme came meanwhile.
                  return;
                }
                supplier->SetImages(details, std::move(images));
                api->ChangeThemes(
                    [&](FirefoxWindowThemes&) { theme->supplier = supplier; });
              },
              weak_factory_.GetWeakPtr(), theme.weak_factory.GetWeakPtr(),
              base::MakeRefCounted<FirefoxThemeSupplier>(parsed),
              details.Clone(), on_toolbars));
  for (size_t i = 0; i < values.size(); ++i) {
    if (!known[i].image.isNull()) {
      on_loaded.Run(Loaded(i, known[i]));
      continue;
    }
    LoadImage(theme.extension_id, values[i], root, on_toolbars,
              base::BindOnce(
                  [](base::RepeatingCallback<void(Loaded)> on_loaded,
                     size_t index, FirefoxThemeImage image) {
                    on_loaded.Run(Loaded(index, std::move(image)));
                  },
                  on_loaded, i));
  }
}

struct ThemeAPI::Svg {
  std::string extension_id;
  GURL url;
  base::FilePath root;
  // What it is drawn for if it has only a viewBox.
  gfx::Size box;
};

void ThemeAPI::LoadImage(const std::string& extension_id,
                         const base::Value& value,
                         const base::FilePath& root,
                         bool on_toolbars,
                         ImageCallback callback) {
  const gfx::Size box = NominalBox(on_toolbars);
  const GURL url = value.is_dict()     ? GradientUrl(value.GetDict(), box)
                   : value.is_string() ? GURL(value.GetString())
                                       : GURL();
  if (!url.is_valid()) {
    std::move(callback).Run(FirefoxThemeImage());
    return;
  }
  if (IsSvg(url)) {
    DrawSvg(Svg(extension_id, url, root, box), gfx::Size(),
            std::move(callback));
    return;
  }
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock()}, base::BindOnce(&ReadImage, url, root),
      base::BindOnce(
          [](base::WeakPtr<ThemeAPI> api, ImageCallback callback,
             std::vector<uint8_t> bytes) {
            if (!api) {
              return;
            }
            data_decoder::DecodeImage(
                &api->decoder_, bytes,
                data_decoder::mojom::ImageCodec::kDefault,
                /*shrink_to_fit=*/true, data_decoder::kDefaultMaxSizeInBytes,
                gfx::Size(),
                base::BindOnce(
                    [](ImageCallback callback, const SkBitmap& bitmap) {
                      std::move(callback).Run(
                          {gfx::ImageSkia::CreateFrom1xBitmap(bitmap)});
                    },
                    std::move(callback)));
          },
          weak_factory_.GetWeakPtr(), std::move(callback)));
}

void ThemeAPI::DrawSvg(Svg svg, const gfx::Size& size, ImageCallback callback) {
  FirefoxSvgImages* svg_images =
      ImageLoader::Get(profile_)->firefox_svg_images();
  auto on_drawn =
      base::BindOnce(&ThemeAPI::OnSvgDrawn, weak_factory_.GetWeakPtr(), svg,
                     size, std::move(callback));
  if (svg.url.SchemeIs(url::kDataScheme)) {
    svg_images->LoadDataUrl(svg.extension_id, svg.url, size,
                            std::move(on_drawn));
    return;
  }
  svg_images->LoadFile(
      ExtensionResource(svg.extension_id, svg.root,
                        file_util::ExtensionURLToRelativeFilePath(svg.url)),
      size, std::move(on_drawn));
}

void ThemeAPI::OnSvgDrawn(Svg svg,
                          const gfx::Size& size,
                          ImageCallback callback,
                          const SkBitmap& bitmap) {
  if (!bitmap.drawsNothing() || !size.IsEmpty()) {
    std::move(callback).Run(
        {.image = gfx::ImageSkia::CreateFrom1xBitmap(bitmap),
         .fits = !size.IsEmpty()});
    return;
  }
  // An SVG with only a viewBox has no size of its own to be drawn at.
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock()},
      base::BindOnce(
          [](const Svg& svg) {
            return ViewBoxSize(ReadImage(svg.url, svg.root), svg.box);
          },
          svg),
      base::BindOnce(
          [](base::WeakPtr<ThemeAPI> api, Svg svg, ImageCallback callback,
             gfx::Size size) {
            if (!api || size.IsEmpty()) {
              std::move(callback).Run(FirefoxThemeImage());
              return;
            }
            api->DrawSvg(std::move(svg), size, std::move(callback));
          },
          weak_factory_.GetWeakPtr(), svg, std::move(callback)));
}

void ThemeAPI::Reset(const std::string& extension_id,
                     std::optional<int> window_id) {
  const FirefoxWindowTheme* theme =
      AddOnTheme(*profile_, window_id ? FindWindow(*window_id) : nullptr);
  if (!theme || theme->extension_id != extension_id) {
    return;
  }
  ChangeThemes([&](FirefoxWindowThemes& themes) {
    if (window_id) {
      themes.by_window.erase(*window_id);
    } else {
      themes.by_window.clear();
      themes.for_all.reset();
    }
  });
  // Firefox's event for a window without an add-on's theme, also when the
  // window falls back to the add-on's theme for all.
  const FirefoxWindowTheme* own = FirefoxWindowThemes::Get(*profile_).own.get();
  DispatchAddOnTheme(
      own && !window_id ? own->details.Clone() : base::DictValue(), window_id);
}

void ThemeAPI::UpdateOwnTheme() {
  const ThemeService* service = ThemeServiceFactory::GetForProfile(profile_);
  const Extension* extension =
      service->UsingPolicyTheme()
          ? nullptr
          : ExtensionRegistry::Get(profile_)->enabled_extensions().GetByID(
                service->GetThemeID());
  const base::DictValue* manifest_theme =
      extension ? GetFirefoxTheme(*extension) : nullptr;
  const bool had_own = !!FirefoxWindowThemes::Get(*profile_).own;
  if (!manifest_theme) {
    if (had_own) {
      own_theme_source_.reset();
      own_theme_ended_ = true;
      ChangeThemes([](FirefoxWindowThemes& themes) { themes.own.reset(); });
    }
    return;
  }

  CustomThemeSupplier* source = service->GetThemeSupplier();
  const base::DictValue* dark_theme = GetFirefoxDarkTheme(*extension);
  const bool dark = dark_theme && service->BrowserUsesDarkColors();
  const bool same_theme = had_own && own_theme_source_ == source;
  if (same_theme && own_theme_dark_ == dark) {
    return;
  }
  own_theme_source_ = source;
  own_theme_dark_ = dark;
  base::DictValue details = manifest_theme->Clone();
  CompleteDetails(*extension, details);
  // As in Firefox, getCurrent() and onUpdated know only the manifest's theme,
  // also while the dark one shows.
  auto theme =
      std::make_unique<FirefoxWindowTheme>(extension->id(), details.Clone());
  base::DictValue shown = dark ? dark_theme->Clone() : details.Clone();
  CompleteDetails(*extension, shown);
  // ThemeService has the theme's image at once when the browser starts, so the
  // first window has it from its first frame.
  MakeLook(
      *theme, shown, *shown.Find("colors"),
      source && !dark ? source->GetImageNamed(IDR_THEME_FRAME).AsBitmap()
                      : SkBitmap(),
      same_theme ? FirefoxWindowThemes::Get(*profile_).own->supplier : nullptr,
      extension->path());
  ChangeThemes([&](FirefoxWindowThemes& themes) {
    if (!same_theme) {
      // As in Firefox, a theme that the user installs or turns on ends
      // theme.update()'s.
      themes.by_window.clear();
      themes.for_all.reset();
    }
    themes.own = std::move(theme);
  });
  if (!same_theme) {
    // chrome://extensions, which shows the warnings of other add-ons, has no
    // themes, so an unpacked one's are in the browser's log.
    if (Manifest::IsUnpackedLocation(extension->location())) {
      for (const base::DictValue* part : {manifest_theme, dark_theme}) {
        for (const std::string& warning :
             part ? Warnings(*part) : std::vector<std::string>()) {
          LOG(WARNING) << extension->name() << ": " << warning;
        }
      }
    }
    DispatchAddOnTheme(std::move(details), std::nullopt);
  }
}

void ThemeAPI::OnExtensionLoaded(content::BrowserContext* browser_context,
                                 const Extension* extension) {
  // At the browser's start, ThemeService has its theme before the extension
  // loads, and tells no one.
  if (extension->is_theme() && !FirefoxWindowThemes::Get(*profile_).own) {
    UpdateOwnTheme();
  }
}

void ThemeAPI::OnExtensionUnloaded(content::BrowserContext* browser_context,
                                   const Extension* extension,
                                   UnloadedExtensionReason reason) {
  // An update may have other images at the same addresses.
  read_images_.reset();
  if (extension->is_theme()) {
    // ThemeService ends it, and UpdateOwnTheme() follows.
    return;
  }
  std::vector<int> windows;
  for (const auto& [window_id, theme] :
       FirefoxWindowThemes::Get(*profile_).by_window) {
    if (theme->extension_id == extension->id() && FindWindow(window_id)) {
      windows.push_back(window_id);
    }
  }
  for (const int window_id : windows) {
    Reset(extension->id(), window_id);
  }
  Reset(extension->id(), std::nullopt);
}

void ThemeAPI::ChangeThemes(
    base::FunctionRef<void(FirefoxWindowThemes&)> change) {
  FirefoxWindowThemes& themes = FirefoxWindowThemes::Get(*profile_);
  std::erase_if(themes.by_window,
                [](const auto& entry) { return !FindWindow(entry.first); });

  struct Look {
    scoped_refptr<FirefoxThemeSupplier> supplier;
    std::optional<ui::ColorProviderKey::ColorMode> color_mode;
    bool operator==(const Look&) const = default;
  };
  const auto look = [](BrowserWindowInterface* window) {
    const FirefoxWindowTheme* theme = FirefoxWindowThemes::Shown(*window);
    return Look{theme ? theme->supplier : nullptr,
                FirefoxWindowThemes::ColorMode(*window)};
  };
  std::map<BrowserWindowInterface*, Look> before;
  GlobalBrowserCollection::GetInstance()->ForEach(
      [&](BrowserWindowInterface* window) {
        if (window->GetProfile() == profile_) {
          before[window] = look(window);
        }
        return true;
      });

  change(themes);

  // Chromium keeps the colours of every theme it has shown, which would add up
  // with add-ons that give one at every tab switch.
  if (++theme_changes_ % 50 == 0) {
    ui::ColorProviderManager::Get().ResetColorProviderCache();
  }
  for (const auto& [window, old] : before) {
    const Look now = look(window);
    BrowserWindowThemeObserver* observer =
        BrowserWindowThemeObserver::From(window);
    if (now == old || !observer) {
      continue;
    }
    // Between two themes of add-ons only colours change, as with a web app's
    // theme. To and from the browser's theme the frame may be another one (a
    // GTK theme's).
    observer->NotifyThemeChanged(now.supplier && old.supplier
                                     ? BrowserThemeChangeType::kWebAppTheme
                                     : BrowserThemeChangeType::kBrowserTheme);
  }
}

void ThemeAPI::DispatchAddOnTheme(base::DictValue theme,
                                  std::optional<int> window_id) {
  EventRouter* router = EventRouter::Get(profile_);
  if (!router || !router->HasEventListener(kOnUpdated)) {
    return;
  }
  auto info = base::DictValue().Set("theme", std::move(theme));
  // An incognito window's goes only to the add-ons that may see it.
  content::BrowserContext* only_for = nullptr;
  if (window_id) {
    info.Set("windowId", *window_id);
    BrowserWindowInterface* window = FindWindow(*window_id);
    if (window && window->GetProfile()->IsOffTheRecord()) {
      only_for = window->GetProfile();
    }
  }
  base::ListValue args;
  args.Append(std::move(info));
  router->BroadcastEvent(std::make_unique<Event>(
      events::FOR_TEST, kOnUpdated,
      base::MakeRefCounted<EventArgs>(std::move(args)), only_for));
}

#endif  // !BUILDFLAG(IS_ANDROID)

template <>
void BrowserContextKeyedAPIFactory<ThemeAPI>::DeclareFactoryDependencies() {
  DependsOn(ExtensionsBrowserClient::Get()->GetExtensionSystemFactory());
  DependsOn(EventRouterFactory::GetInstance());
  DependsOn(ThemeServiceFactory::GetInstance());
#if !BUILDFLAG(IS_ANDROID)
  DependsOn(ExtensionRegistryFactory::GetInstance());
#endif
}

ExtensionFunction::ResponseAction ThemeGetCurrentFunction::Run() {
#if BUILDFLAG(IS_ANDROID)
  // Firefox's empty theme.
  return RespondNow(WithArguments(Theme(base::Value())));
#else
  std::string error;
  const std::optional<int> window_id = WindowIdArgument(*this, args(), error);
  if (!error.empty()) {
    return RespondNow(Error(std::move(error)));
  }
  Profile* profile = Profile::FromBrowserContext(browser_context());
  return RespondNow(WithArguments(ThemeOf(
      *profile, window_id ? FindWindow(*window_id)
                          : LastActiveWindow(
                                *profile, include_incognito_information()))));
#endif
}

ExtensionFunction::ResponseAction ThemeUpdateFunction::Run() {
#if !BUILDFLAG(IS_ANDROID)
  EXTENSION_FUNCTION_VALIDATE(args().size() == 2 && args()[1].is_dict());
  std::string error;
  const std::optional<int> window_id = WindowIdArgument(*this, args(), error);
  if (!error.empty()) {
    return RespondNow(Error(std::move(error)));
  }
  if (ThemeAPI* api = ThemeAPI::GetFactoryInstance()->Get(browser_context())) {
    const base::DictValue& details = args()[1].GetDict();
    for (const std::string& warning : Warnings(details)) {
      WriteToConsole(blink::mojom::ConsoleMessageLevel::kWarning, warning);
    }
    api->Update(*extension(), window_id, details.Clone());
  }
#endif
  return RespondNow(NoArguments());
}

ExtensionFunction::ResponseAction ThemeResetFunction::Run() {
#if !BUILDFLAG(IS_ANDROID)
  std::string error;
  const std::optional<int> window_id = WindowIdArgument(*this, args(), error);
  if (!error.empty()) {
    return RespondNow(Error(std::move(error)));
  }
  if (ThemeAPI* api = ThemeAPI::GetFactoryInstance()->Get(browser_context())) {
    api->Reset(extension()->id(), window_id);
  }
#endif
  return RespondNow(NoArguments());
}

}  // namespace extensions
