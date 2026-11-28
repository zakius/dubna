// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/preference/firefox_context_menu_show_event.h"

#include "base/json/json_writer.h"
#include "base/values.h"
#include "build/build_config.h"
#include "chrome/browser/profiles/profile.h"
#include "components/prefs/pref_registry_simple.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/web_contents.h"
#include "third_party/blink/public/common/web_preferences/web_preferences.h"

namespace extensions {

namespace {

constexpr char kMouseUp[] = "mouseup";
constexpr char kMouseDown[] = "mousedown";

}  // namespace

void RegisterFirefoxContextMenuShowEventPref(PrefRegistrySimple* registry) {
  // Blink's default: on mouseup on Windows only.
  registry->RegisterBooleanPref(kFirefoxContextMenuOnMouseUp,
                                BUILDFLAG(IS_WIN));
}

std::optional<base::Value>
FirefoxContextMenuShowEventTransformer::ExtensionToBrowserPref(
    const base::Value& extension_pref,
    std::string& error,
    bool& bad_message) {
  const std::string* value = extension_pref.GetIfString();
  if (value && *value == kMouseUp) {
    return base::Value(true);
  }
  if (value && *value == kMouseDown) {
    return base::Value(false);
  }
  // Firefox's error.
  std::string shown =
      value ? *value : base::WriteJson(extension_pref).value_or("");
  error = shown + " is not a valid value for contextMenuShowEvent.";
  return std::nullopt;
}

std::optional<base::Value>
FirefoxContextMenuShowEventTransformer::BrowserToExtensionPref(
    const base::Value& browser_pref,
    bool is_incognito_profile) {
  if (browser_pref.GetBool()) {
    return base::Value(kMouseUp);
  }
  return base::Value(kMouseDown);
}

void SetFirefoxContextMenuShowEvent(
    content::WebContents& web_contents,
    blink::web_pref::WebPreferences& web_prefs) {
  const PrefService& prefs =
      *Profile::FromBrowserContext(web_contents.GetBrowserContext())
           ->GetPrefs();
  web_prefs.context_menu_on_mouse_up =
      prefs.GetBoolean(kFirefoxContextMenuOnMouseUp);
}

}  // namespace extensions
