// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/tabs/firefox_window_options.h"

#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "build/build_config.h"
#include "chrome/browser/extensions/api/tabs/windows_util.h"
#include "chrome/browser/extensions/browser_extension_window_controller.h"
#include "chrome/browser/extensions/extension_tab_util.h"
#include "chrome/browser/extensions/firefox_page_overrides.h"
#include "chrome/browser/extensions/window_controller.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/tab_list/tab_list_interface.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface_iterator.h"
#include "chrome/common/webui_url_constants.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_user_data.h"
#include "extensions/browser/extension_function.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/browser/extension_util.h"
#include "extensions/common/constants.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/manifest_handlers/web_accessible_resources_info.h"
#include "third_party/blink/public/common/web_preferences/web_preferences.h"
#include "ui/base/base_window.h"
#include "ui/display/display.h"
#include "ui/display/screen.h"
#include "ui/gfx/geometry/rect.h"
#include "url/firefox_url.h"
#include "url/gurl.h"
#include "url/origin.h"

#if !BUILDFLAG(IS_ANDROID)
#include "chrome/browser/ui/browser_window.h"
#include "chrome/browser/ui/window_metadata/window_metadata_controller.h"
#endif

namespace extensions {

namespace {

// Firefox's distance of a new window from the last one.
constexpr int kNewWindowOffset = 10;

// On a tab whose scripts may close it.
class ScriptsMayClose : public content::WebContentsUserData<ScriptsMayClose> {
 public:
  ~ScriptsMayClose() override = default;

  static void LetScriptsCloseTab(content::WebContents& contents) {
    CreateForWebContents(&contents);
    contents.OnWebPreferencesChanged();
  }

 private:
  friend class content::WebContentsUserData<ScriptsMayClose>;
  explicit ScriptsMayClose(content::WebContents* contents)
      : content::WebContentsUserData<ScriptsMayClose>(*contents) {}

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

WEB_CONTENTS_USER_DATA_KEY_IMPL(ScriptsMayClose);

// Whether `url` is a page of another add-on, or of none, that `extension` may
// not open from a list of URLs.
bool IsOtherAddOnsOwnPage(const ExtensionFunction& function, const GURL& url) {
  const Extension& extension = *function.extension();
  if (!url.SchemeIs(kExtensionScheme) || url.host() == extension.id()) {
    return false;
  }
  const Extension* const other =
      ExtensionRegistry::Get(function.browser_context())
          ->enabled_extensions()
          .GetByID(std::string(url.host()));
  const url::Origin origin = extension.origin();
  return !other || !WebAccessibleResourcesInfo::IsResourceWebAccessible(
                       other, std::string(url.path()), &origin);
}

gfx::Rect WorkAreaFor(const gfx::Rect& bounds) {
  return display::Screen::Get()->GetDisplayMatching(bounds).work_area();
}

// The bounds of the last focused normal window that `function` may see, or
// empty.
gfx::Rect LastNormalWindowBounds(const ExtensionFunction& function) {
  gfx::Rect bounds;
  ForEachCurrentBrowserWindowInterfaceOrderedByActivation(
      [&](BrowserWindowInterface* browser) {
        if (browser->GetType() != BrowserWindowInterface::TYPE_NORMAL ||
            !windows_util::CanOperateOnWindow(
                &function, BrowserExtensionWindowController::From(browser),
                WindowController::kNoWindowFilter)) {
          return true;
        }
        ui::BaseWindow* window = browser->GetWindow();
        bounds = window->IsMinimized() ? window->GetRestoredBounds()
                                       : window->GetBounds();
        return false;
      });
  return bounds;
}

// Firefox's sanitizePositionParams().
void PlaceNewWindow(const ExtensionFunction& function,
                    api::windows::Create::Params::CreateData& create_data) {
  if (!create_data.left && !create_data.top) {
    return;
  }
  gfx::Rect bounds = LastNormalWindowBounds(function);
  bounds.Offset(kNewWindowOffset, kNewWindowOffset);
  bounds.set_size({create_data.width.value_or(bounds.width()),
                   create_data.height.value_or(bounds.height())});
  bounds.set_origin({create_data.left.value_or(bounds.x()),
                     create_data.top.value_or(bounds.y())});
  bounds.AdjustToFit(WorkAreaFor(bounds));
  create_data.left = bounds.x();
  create_data.top = bounds.y();
  if (create_data.width) {
    create_data.width = bounds.width();
  }
  if (create_data.height) {
    create_data.height = bounds.height();
  }
}

}  // namespace

std::optional<std::string> CheckFirefoxPrivateWindow(
    const ExtensionFunction& function,
    const std::optional<api::windows::Create::Params::CreateData>&
        create_data) {
  if (!function.extension() || !IsFirefoxAddOn(*function.extension()) ||
      !create_data || !create_data->incognito.value_or(false) ||
      util::IsIncognitoEnabled(function.extension()->id(),
                               function.browser_context())) {
    return std::nullopt;
  }
  return "Extension does not have permission for incognito mode";
}

std::optional<std::string> PrepareFirefoxWindow(
    const ExtensionFunction& function,
    std::optional<api::windows::Create::Params::CreateData>& create_data,
    std::vector<GURL>& urls) {
  if (!function.extension() || !IsFirefoxAddOn(*function.extension())) {
    return std::nullopt;
  }
  const bool opens_private_window =
      create_data && create_data->incognito.value_or(false);
  const bool takes_tab = create_data && create_data->tab_id;
  if (urls.empty() && !takes_tab && !opens_private_window) {
    GURL home_page = FirefoxNewWindowPage(
        *Profile::FromBrowserContext(function.browser_context()));
    if (home_page.is_valid()) {
      urls.push_back(std::move(home_page));
    }
  }
  if (!create_data) {
    return std::nullopt;
  }
  if (create_data->tab_id) {
    if (create_data->url) {
      return "`tabId` may not be used in conjunction with `url`";
    }
    if (create_data->allow_scripts_to_close.value_or(false)) {
      return "`tabId` may not be used in conjunction with "
             "`allowScriptsToClose`";
    }
  } else if (urls.empty() &&
             (create_data->type == api::windows::CreateType::kPopup ||
              create_data->type == api::windows::CreateType::kPanel)) {
    urls.push_back(chrome::ChromeUINewTabURLAsGURL());
  }
  if (create_data->url && create_data->url->as_strings) {
    for (const GURL& url : urls) {
      if (IsOtherAddOnsOwnPage(function, url)) {
        // With the scheme that add-ons know.
        return base::StrCat({"Illegal URL: ", url::kFirefoxAddOnScheme,
                             url.spec().substr(url.scheme().size())});
      }
    }
  }
  PlaceNewWindow(function, *create_data);
  return std::nullopt;
}

void SetUpFirefoxWindow(
    const Extension* extension,
    const std::optional<api::windows::Create::Params::CreateData>& create_data,
    const std::vector<GURL>& urls,
    BrowserWindowInterface& window) {
  if (!extension || !IsFirefoxAddOn(*extension) || !create_data) {
    return;
  }
  // Firefox's default: a window for one page of an add-on.
  bool one_add_on_page = create_data->url && create_data->url->as_string &&
                         urls.size() == 1 && urls[0].SchemeIs(kExtensionScheme);
  if (create_data->allow_scripts_to_close.value_or(one_add_on_page)) {
    TabListInterface* tabs = TabListInterface::From(&window);
    for (int i = 0; i < tabs->GetTabCount(); ++i) {
      ScriptsMayClose::LetScriptsCloseTab(*tabs->GetTab(i)->GetContents());
    }
  }
  SetFirefoxTitlePreface(extension, create_data->title_preface, window);
}

void MoveFirefoxWindowOntoScreen(
    const Extension* extension,
    const api::windows::Update::Params::UpdateInfo& update_info,
    gfx::Rect& bounds) {
  if (!extension || !IsFirefoxAddOn(*extension)) {
    return;
  }
  gfx::Rect work_area = WorkAreaFor(bounds);
  gfx::Rect visible = gfx::IntersectRects(work_area, bounds);
  bool mostly_visible = visible.size().Area64() * 2 >= bounds.size().Area64();
  if (update_info.left || update_info.top || !mostly_visible) {
    bounds.AdjustToFit(work_area);
  }
}

void SetFirefoxTitlePreface(const Extension* extension,
                            const std::optional<std::string>& title_preface,
                            BrowserWindowInterface& window) {
#if !BUILDFLAG(IS_ANDROID)
  if (!extension || !IsFirefoxAddOn(*extension) || !title_preface) {
    return;
  }
  auto* metadata = WindowMetadataController::From(&window);
  metadata->set_firefox_title_preface(
      metadata->FormatTitleForDisplay(base::UTF8ToUTF16(*title_preface)));
  auto* browser_window = BrowserWindow::FromBrowser(&window);
  browser_window->UpdateTitleBar();
#endif
}

void AddFirefoxWindowTitle(const Extension* extension,
                           mojom::ContextType context,
                           BrowserWindowInterface& window,
                           base::DictValue& value) {
#if !BUILDFLAG(IS_ANDROID)
  if (!extension || !IsFirefoxAddOn(*extension)) {
    return;
  }
  tabs::TabInterface* tab = TabListInterface::From(&window)->GetActiveTab();
  if (!tab || ExtensionTabUtil::GetScrubTabBehavior(extension, context,
                                                    tab->GetContents())
                      .committed_info != ExtensionTabUtil::kDontScrubTab) {
    return;
  }
  value.Set(
      "title",
      base::UTF16ToUTF8(
          WindowMetadataController::From(&window)->GetWindowTitleForCurrentTab(
              /*include_app_name=*/true)));
#endif
}

void SetFirefoxScriptsMayClose(content::WebContents& contents,
                               blink::web_pref::WebPreferences& preferences) {
  if (ScriptsMayClose::FromWebContents(&contents)) {
    preferences.allow_scripts_to_close_windows = true;
  }
}

}  // namespace extensions
