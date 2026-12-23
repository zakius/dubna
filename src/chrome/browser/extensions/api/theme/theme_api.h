// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_THEME_THEME_API_H_
#define CHROME_BROWSER_EXTENSIONS_API_THEME_THEME_API_H_

#include <optional>
#include <string>

#include "base/functional/function_ref.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "base/values.h"
#include "build/build_config.h"
#include "chrome/browser/themes/theme_service.h"
#include "chrome/browser/themes/theme_service_observer.h"
#include "extensions/browser/browser_context_keyed_api_factory.h"
#include "extensions/browser/extension_function.h"
#include "ui/native_theme/native_theme.h"
#include "ui/native_theme/native_theme_observer.h"

#if !BUILDFLAG(IS_ANDROID)
#include "base/files/file_path.h"
#include "base/memory/scoped_refptr.h"
#include "chrome/browser/themes/custom_theme_supplier.h"
#include "chrome/browser/themes/firefox_window_themes.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/browser/extension_registry_observer.h"
#include "services/data_decoder/public/cpp/data_decoder.h"
#include "third_party/skia/include/core/SkBitmap.h"
#endif

class Profile;

namespace extensions {

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): Firefox's theme API and
// static themes. Keeps the themes that add-ons give the windows
// (firefox_window_themes.h), and fires theme.onUpdated for them and when the
// browser's theme changes: the browser's own (ThemeService) or the system's
// (light or dark, a GTK theme), which the browser follows.
class ThemeAPI : public BrowserContextKeyedAPI,
#if !BUILDFLAG(IS_ANDROID)
                 public ExtensionRegistryObserver,
#endif
                 public ThemeServiceObserver,
                 public ui::NativeThemeObserver {
 public:
  explicit ThemeAPI(content::BrowserContext* context);
  ThemeAPI(const ThemeAPI&) = delete;
  ThemeAPI& operator=(const ThemeAPI&) = delete;
  ~ThemeAPI() override;

  static BrowserContextKeyedAPIFactory<ThemeAPI>* GetFactoryInstance();

#if !BUILDFLAG(IS_ANDROID)
  // theme.update() and theme.reset(), for the window with an ID or for all.
  void Update(const Extension& extension,
              std::optional<int> window_id,
              base::DictValue details);
  void Reset(const std::string& extension_id, std::optional<int> window_id);

  // KeyedService:
  void Shutdown() override;
#endif

 private:
  friend class BrowserContextKeyedAPIFactory<ThemeAPI>;

  static const char* service_name() { return "ThemeAPI"; }
  static const bool kServiceIsNULLWhileTesting = true;
  static const bool kServiceRedirectedInIncognito = true;

  // ThemeServiceObserver:
  void OnThemeChanged() override;

  // ui::NativeThemeObserver:
  void OnNativeThemeUpdated(ui::NativeTheme* observed_theme) override;

#if BUILDFLAG(IS_LINUX)
  // Observes the GTK or Qt theme while the regular windows follow it
  // (BrowserWidget::SelectNativeTheme()): only that theme tells that its
  // colours changed.
  void ObserveLinuxTheme();
#endif

  // Dispatches onUpdated once the windows have their new colours: they take
  // them from their own observers, which may run after these. One change can
  // reach both observers, and gives one event; a notice that changes no colour
  // gives none.
  void ScheduleOnUpdated();
  void DispatchOnUpdated();

#if !BUILDFLAG(IS_ANDROID)
  // ExtensionRegistryObserver:
  void OnExtensionLoaded(content::BrowserContext* browser_context,
                         const Extension* extension) override;
  void OnExtensionUnloaded(content::BrowserContext* browser_context,
                           const Extension* extension,
                           UnloadedExtensionReason reason) override;

  // Follows ThemeService's theme when that becomes, or was, the static theme of
  // a Firefox add-on: ThemeService installs, keeps and ends it as any theme
  // extension, and FirefoxWindowThemes shows it.
  void UpdateOwnTheme();

  // Gives `theme` its supplier: the given colours, over the browser's for the
  // rest, and its frame image, which is `image` or else read from its URL or
  // from the add-on's folder. Until that is read, `theme` has the look of
  // `previous`, the theme that it replaces.
  void MakeLook(FirefoxWindowTheme& theme,
                const base::Value& colors,
                SkBitmap image,
                const FirefoxWindowTheme* previous,
                const base::FilePath& root);

  // Runs `change` and repaints the windows that show another theme after it.
  void ChangeThemes(base::FunctionRef<void(FirefoxWindowThemes&)> change);

  // Shows `supplier` once its frame image is decoded, or without an image that
  // can't be.
  void OnFrameImage(base::WeakPtr<FirefoxWindowTheme> theme,
                    scoped_refptr<FirefoxThemeSupplier> supplier,
                    const std::string& url,
                    const SkBitmap& image);

  // onUpdated for an add-on's theme.
  void DispatchAddOnTheme(base::DictValue theme, std::optional<int> window_id);
#endif

  raw_ptr<Profile> profile_;
  base::ScopedObservation<ThemeService, ThemeServiceObserver> observation_{
      this};
  base::ScopedObservation<ui::NativeTheme, ui::NativeThemeObserver>
      native_theme_observation_{this};
#if BUILDFLAG(IS_LINUX)
  base::ScopedObservation<ui::NativeTheme, ui::NativeThemeObserver>
      linux_theme_observation_{this};
#endif
  bool on_updated_scheduled_ = false;
  // The theme of a regular window at the last change, which the last onUpdated
  // gave if anyone listened.
  std::optional<base::DictValue> last_theme_;
#if !BUILDFLAG(IS_ANDROID)
  base::ScopedObservation<ExtensionRegistry, ExtensionRegistryObserver>
      registry_observation_{this};
  // Decodes frame images outside the browser process. Kept, since some add-ons
  // give a new image at every tab switch.
  data_decoder::DataDecoder decoder_;
  int theme_changes_ = 0;
  // As last_theme_, for an incognito window.
  std::optional<base::DictValue> last_incognito_theme_;
  // ThemeService's theme that FirefoxWindowThemes::own came from.
  scoped_refptr<CustomThemeSupplier> own_theme_source_;
  // The next onUpdated tells that it ended.
  bool own_theme_ended_ = false;
#endif
  base::WeakPtrFactory<ThemeAPI> weak_factory_{this};
};

template <>
void BrowserContextKeyedAPIFactory<ThemeAPI>::DeclareFactoryDependencies();

// Their histogram value is UNKNOWN, so that the upstreams' additions to that
// enum can't conflict with it.
class ThemeGetCurrentFunction : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("theme.getCurrent", UNKNOWN)

 protected:
  ~ThemeGetCurrentFunction() override = default;
  ResponseAction Run() override;
};

class ThemeUpdateFunction : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("theme.update", UNKNOWN)

 protected:
  ~ThemeUpdateFunction() override = default;
  ResponseAction Run() override;
};

class ThemeResetFunction : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("theme.reset", UNKNOWN)

 protected:
  ~ThemeResetFunction() override = default;
  ResponseAction Run() override;
};

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_THEME_THEME_API_H_
