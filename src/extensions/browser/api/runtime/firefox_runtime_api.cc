// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/api/runtime/firefox_runtime_api.h"

#include <algorithm>
#include <array>
#include <string>
#include <string_view>

#include "base/json/string_escape.h"
#include "base/strings/strcat.h"
#include "base/values.h"
#include "base/version_info/version_info.h"
#include "components/prefs/pref_registry_simple.h"
#include "components/prefs/pref_service.h"
#include "components/user_prefs/user_prefs.h"
#include "content/public/browser/browser_context.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/common/api/runtime.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/manifest.h"
#include "extensions/common/manifest_handlers/options_page_info.h"
#include "url/gurl.h"

namespace extensions {

namespace {

// The Gecko IDs of the add-ons that work only when told they run in Firefox,
// as corpus runs find them (dubna's webextensions/README.md).
constexpr auto kNamedFirefox = std::to_array<std::string_view>({
    // Temporary Containers: it makes the default container's ID,
    // "firefox-default", from the name.
    "{c607c8df-14a7-4f28-894f-29e8722976af}",
    // Yomitan: it asks the browser to keep its dictionaries only if the vendor
    // is "Mozilla".
    "{6b733b82-9261-47ee-a595-2dda294a4d08}",
});

// Whether `extension` is told it runs in Firefox.
bool NamedFirefox(const Extension& extension, const PrefService& prefs) {
  const base::DictValue& manifest = *extension.manifest()->value();
  const std::string* gecko_id =
      manifest.FindStringByDottedPath("browser_specific_settings.gecko.id");
  if (!gecko_id) {
    gecko_id = manifest.FindStringByDottedPath("applications.gecko.id");
  }
  if (gecko_id &&
      std::ranges::find(kNamedFirefox, *gecko_id) != kNamedFirefox.end()) {
    return true;
  }
  for (const base::Value& entry : prefs.GetList(kFirefoxNamedAddOns)) {
    if (entry.is_string() && (entry.GetString() == extension.id() ||
                              (gecko_id && entry.GetString() == *gecko_id))) {
      return true;
    }
  }
  return false;
}

}  // namespace

void RegisterFirefoxRuntimePrefs(PrefRegistrySimple* registry) {
  registry->RegisterListPref(kFirefoxNamedAddOns);
}

void AddFirefoxInstallDetails(content::BrowserContext& context,
                              const ExtensionId& id,
                              base::DictValue& details) {
  const Extension* extension =
      ExtensionRegistry::Get(&context)->GetInstalledExtension(id);
  if (!extension || !IsFirefoxAddOn(*extension)) {
    return;
  }
  details.Set("temporary", Manifest::IsUnpackedLocation(extension->location()));
  const std::string* reason = details.FindString("reason");
  if (reason && *reason == "chrome_update") {
    details.Set("reason", "browser_update");
  }
}

std::string FirefoxOptionsPageError(const Extension& extension) {
  return IsFirefoxAddOn(extension) &&
                 !OptionsPageInfo::HasOptionsPage(&extension)
             ? "No `options_ui` declared"
             : std::string();
}

std::string FirefoxUninstallUrlError(const Extension& extension,
                                     const std::string& url) {
  if (!IsFirefoxAddOn(extension) || url.empty()) {
    return std::string();
  }
  const GURL gurl(url);
  if (!gurl.is_valid()) {
    return base::StrCat({"Invalid URL: ", base::GetQuotedJSONString(url)});
  }
  return gurl.SchemeIsHTTPOrHTTPS() ? std::string()
                                    : "url must have the scheme http or https";
}

ExtensionFunction::ResponseAction RuntimeGetBrowserInfoFunction::Run() {
  // Add-ons take the function's presence as "this is Firefox", and compare
  // the version with Firefox versions that added an API ("version >= 53"):
  // Chromium's version is past them, so they take the paths for a current
  // Firefox. `name` is the browser's own, not "Firefox": add-ons compare it
  // with "Firefox" mostly to work around Firefox's bugs or to link to
  // Firefox's help, which would be wrong here. The add-ons that work only
  // when named Firefox are listed, and get Firefox's name and vendor.
  api::runtime::GetBrowserInfo::Results::BrowserInfo info;
  if (NamedFirefox(*extension(),
                   *user_prefs::UserPrefs::Get(browser_context()))) {
    info.name = "Firefox";
    info.vendor = "Mozilla";
  } else {
    info.name = std::string(version_info::GetProductName());
    info.vendor = info.name;
  }
  info.version = std::string(version_info::GetVersionNumber());
  info.build_id = info.version;
  return RespondNow(
      ArgumentList(api::runtime::GetBrowserInfo::Results::Create(info)));
}

}  // namespace extensions
