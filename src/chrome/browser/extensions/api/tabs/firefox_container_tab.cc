// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/tabs/firefox_container_tab.h"

#include <algorithm>
#include <memory>

#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "build/build_config.h"
#include "chrome/browser/containers/containers_service.h"
#include "chrome/browser/containers/containers_service_factory.h"
#include "chrome/browser/containers/containers_tabs.h"
#include "chrome/browser/extensions/firefox_cookie_store.h"
#include "chrome/browser/prefs/incognito_mode_prefs.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/navigator/browser_navigator.h"
#include "chrome/browser/ui/navigator/browser_navigator_params.h"
#include "chrome/common/webui_url_constants.h"
#include "components/policy/core/common/policy_pref_names.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/site_instance.h"
#include "content/public/browser/web_contents.h"
#include "extensions/browser/firefox_content_script_stores.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/mojom/api_permission_id.mojom-shared.h"
#include "extensions/common/permissions/permissions_data.h"
#include "ui/base/window_open_disposition.h"
#include "url/gurl.h"

namespace extensions {

base::expected<std::string, std::string> FirefoxContainerForNewTabs(
    const Extension* extension,
    content::BrowserContext& context,
    bool incognito,
    const std::string& cookie_store_id) {
  if (!extension || !IsFirefoxAddOn(*extension)) {
    return base::ok(std::string());
  }
  // Firefox's checks, in Firefox's order (getUserContextIdForCookieStoreId).
  if (!extension->permissions_data()->HasAPIPermission(
          mojom::APIPermissionID::kCookie)) {
    return base::unexpected(
        base::StrCat({"No permission for cookieStoreId: ", cookie_store_id}));
  }
  bool is_private = cookie_store_id == kFirefoxPrivateCookieStore;
  bool is_container = base::StartsWith(cookie_store_id, kFirefoxContainerPrefix);
  if (!is_private && !is_container &&
      cookie_store_id != kFirefoxDefaultCookieStore) {
    return base::unexpected(
        base::StrCat({"Illegal cookieStoreId: ", cookie_store_id}));
  }
  if (incognito && !is_private) {
    return base::unexpected(
        "Illegal to set non-private cookieStoreId in a private window");
  }
  if (!incognito && is_private) {
    return base::unexpected(
        "Illegal to set private cookieStoreId in a non-private window");
  }
  if (!is_container) {
    return base::ok(std::string());
  }
  Profile* profile = Profile::FromBrowserContext(&context)->GetOriginalProfile();
  // Firefox's permanent private browsing is the policy that forces private
  // windows.
  if (IncognitoModePrefs::GetAvailability(profile) ==
      policy::IncognitoModeAvailability::kForced) {
    return base::unexpected(
        "Contextual identities are unavailable in permanent private browsing "
        "mode");
  }
  containers::ContainersService* service =
      containers::ContainersServiceFactory::GetForProfile(profile);
  if (!service) {
    return base::unexpected("Contextual identities are currently disabled");
  }
  // Not a container the user deleted, whose storage waits for the next
  // start: add-ons no longer see it.
  std::optional<std::string> id = ContainerOfFirefoxCookieStore(cookie_store_id);
  if (!id || !firefox_content_scripts::HasContainer(profile, *id)) {
    return base::unexpected(
        base::StrCat({"No cookie store exists with ID ", cookie_store_id}));
  }
  return base::ok(*id);
}

base::expected<std::string, std::string> FirefoxContainerForNewWindow(
    const Extension* extension,
    content::BrowserContext& context,
    std::optional<bool> incognito,
    const std::string& cookie_store_id,
    std::vector<GURL>& urls) {
  base::expected<std::string, std::string> container =
      FirefoxContainerForNewTabs(extension, context, incognito.value_or(false),
                                 cookie_store_id);
#if BUILDFLAG(IS_ANDROID)
  // A new window there loads its first URL in the tab it already has, which
  // isn't in the container. Firefox for Android has no windows.create().
  if (container.has_value() && !container->empty()) {
    return base::unexpected(
        "windows.create() can't open a container's tabs on Android");
  }
#endif
  if (container.has_value() && !container->empty() && urls.empty()) {
    urls.push_back(chrome::ChromeUINewTabURLAsGURL());
  }
  return container;
}

std::optional<std::string> FirefoxMovedTabCookieStoreError(
    const std::string& cookie_store_id,
    content::WebContents& contents) {
  if (cookie_store_id == FirefoxCookieStoreId(&contents)) {
    return std::nullopt;
  }
  return "`cookieStoreId` must match the tab's cookieStoreId";
}

base::WeakPtr<content::NavigationHandle> NavigateInFirefoxContainer(
    NavigateParams& params,
    const std::string& container_id) {
  bool new_tab =
      params.disposition == WindowOpenDisposition::kNewForegroundTab ||
      params.disposition == WindowOpenDisposition::kNewBackgroundTab;
  if (container_id.empty() || !new_tab || params.contents_to_insert) {
    return Navigate(&params);
  }
  Profile* profile = params.browser->GetProfile();
  content::WebContents::CreateParams create_params(
      profile, containers::SiteInstanceIn(profile, container_id, params.url));
  create_params.initially_hidden =
      params.disposition == WindowOpenDisposition::kNewBackgroundTab;
  params.contents_to_insert = content::WebContents::Create(create_params);
  content::WebContents* contents = params.contents_to_insert.get();
  Navigate(&params);
  // Navigate() stopped early and left the contents in `params`.
  if (params.contents_to_insert) {
    return nullptr;
  }
  // Loads once in its tab strip, where its tab helpers watch it.
  content::NavigationController::LoadURLParams load(params.url);
  load.transition_type = params.transition;
  load.initiator_origin = params.initiator_origin;
  load.referrer = params.referrer;
  load.extra_headers = params.extra_headers;
  return contents->GetController().LoadURLWithParams(load);
}

bool MatchesFirefoxCookieStore(
    content::WebContents& contents,
    const api::tabs::Query::Params::QueryInfo::CookieStoreId& cookie_store_id) {
  std::string store = FirefoxCookieStoreId(&contents);
  if (cookie_store_id.as_string) {
    return *cookie_store_id.as_string == store;
  }
  return cookie_store_id.as_strings &&
         std::ranges::find(*cookie_store_id.as_strings, store) !=
             cookie_store_id.as_strings->end();
}

}  // namespace extensions
