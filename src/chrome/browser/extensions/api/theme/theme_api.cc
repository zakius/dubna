// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/theme/theme_api.h"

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
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/strings/string_util.h"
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
#include "net/base/data_url.h"
#include "services/data_decoder/public/cpp/decode_image.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/color/color_provider_manager.h"
#include "ui/gfx/geometry/size.h"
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

// images.theme_frame, or null.
const std::string* FrameImage(const base::DictValue& details) {
  const std::string* image =
      details.FindStringByDottedPath("images.theme_frame");
  return image && !image->empty() ? image : nullptr;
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
  auto theme = std::make_unique<FirefoxWindowTheme>(profile_, extension.id(),
                                                    details.Clone());
  const FirefoxWindowTheme* previous =
      AddOnTheme(*profile_, window_id ? window : nullptr);
  // The browser's own colours, which getCurrent() gave, stand for Firefox's
  // empty theme: Automatic Dark gives them back with another color_scheme, and
  // the browser's theme has its own colours for that.
  const base::Value& given = *details.Find("colors");
  const base::Value none;
  const std::string* frame_image = FrameImage(details);
  const bool same_image = previous && previous->supplier && frame_image &&
                          previous->supplier->frame_image_url() == *frame_image;
  MakeLook(*theme, given == Colors(window) ? none : given,
           same_image ? previous->supplier->frame_image() : SkBitmap(),
           previous, extension.path());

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
                        const base::Value& colors,
                        SkBitmap image,
                        const FirefoxWindowTheme* previous,
                        const base::FilePath& root) {
  theme.color_mode = ColorMode(theme.details);
  const std::string* frame_image = FrameImage(theme.details);
  const bool has_image = !image.drawsNothing();
  scoped_refptr<FirefoxThemeSupplier> shown =
      previous ? previous->supplier : nullptr;
  if (shown && previous->details == theme.details &&
      (!frame_image || has_image)) {
    // The same theme again, which some add-ons give at every tab switch.
    theme.supplier = shown;
    return;
  }

  std::map<std::string, SkColor> parsed;
  if (colors.is_dict()) {
    for (const auto [name, value] : colors.GetDict()) {
      if (const std::optional<SkColor> color = ParseColor(value)) {
        parsed[name] = *color;
      }
    }
  }
  if (parsed.empty() && !frame_image) {
    return;
  }
  theme.supplier = base::MakeRefCounted<FirefoxThemeSupplier>(parsed);
  if (!frame_image) {
    return;
  }
  if (has_image) {
    theme.supplier->SetFrameImage(*frame_image, image);
    return;
  }
  // Until the image is there, the window keeps the last theme's look, so that
  // it changes once, or else has the colours alone.
  if (shown) {
    theme.supplier = shown;
  }
  const GURL url(*frame_image);
  auto on_image = base::BindOnce(
      &ThemeAPI::OnFrameImage, weak_factory_.GetWeakPtr(),
      theme.weak_factory.GetWeakPtr(),
      base::MakeRefCounted<FirefoxThemeSupplier>(parsed), *frame_image);
  if (IsSvg(url)) {
    FirefoxSvgImages* svg_images =
        ImageLoader::Get(profile_)->firefox_svg_images();
    if (url.SchemeIs(url::kDataScheme)) {
      svg_images->LoadDataUrl(theme.extension_id, url, gfx::Size(),
                              std::move(on_image));
    } else {
      svg_images->LoadFile(
          ExtensionResource(theme.extension_id, root,
                            file_util::ExtensionURLToRelativeFilePath(url)),
          gfx::Size(), std::move(on_image));
    }
    return;
  }
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock()}, base::BindOnce(&ReadImage, url, root),
      base::BindOnce(
          [](base::WeakPtr<ThemeAPI> api,
             base::OnceCallback<void(const SkBitmap&)> done,
             std::vector<uint8_t> bytes) {
            if (!api) {
              return;
            }
            data_decoder::DecodeImage(&api->decoder_, bytes,
                                      data_decoder::mojom::ImageCodec::kDefault,
                                      /*shrink_to_fit=*/true,
                                      data_decoder::kDefaultMaxSizeInBytes,
                                      gfx::Size(), std::move(done));
          },
          weak_factory_.GetWeakPtr(), std::move(on_image)));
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
  if (had_own && own_theme_source_ == source) {
    return;
  }
  own_theme_source_ = source;
  base::DictValue details = manifest_theme->Clone();
  CompleteDetails(*extension, details);
  auto theme = std::make_unique<FirefoxWindowTheme>(profile_, extension->id(),
                                                    details.Clone());
  // ThemeService has the image at once when the browser starts, so the first
  // window has it from its first frame.
  MakeLook(
      *theme, *details.Find("colors"),
      source ? source->GetImageNamed(IDR_THEME_FRAME).AsBitmap() : SkBitmap(),
      /*previous=*/nullptr, extension->path());
  ChangeThemes([&](FirefoxWindowThemes& themes) {
    // As in Firefox, a theme that the user installs or turns on ends
    // theme.update()'s.
    themes.by_window.clear();
    themes.for_all.reset();
    themes.own = std::move(theme);
  });
  DispatchAddOnTheme(std::move(details), std::nullopt);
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

void ThemeAPI::OnFrameImage(base::WeakPtr<FirefoxWindowTheme> theme,
                            scoped_refptr<FirefoxThemeSupplier> supplier,
                            const std::string& url,
                            const SkBitmap& image) {
  if (!theme) {
    // Another theme came meanwhile.
    return;
  }
  if (!image.drawsNothing()) {
    supplier->SetFrameImage(url, image);
  }
  ChangeThemes([&](FirefoxWindowThemes&) { theme->supplier = supplier; });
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
    api->Update(*extension(), window_id, args()[1].GetDict().Clone());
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
