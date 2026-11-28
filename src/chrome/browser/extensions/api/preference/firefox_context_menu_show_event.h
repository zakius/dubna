// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_PREFERENCE_FIREFOX_CONTEXT_MENU_SHOW_EVENT_H_
#define CHROME_BROWSER_EXTENSIONS_API_PREFERENCE_FIREFOX_CONTEXT_MENU_SHOW_EVENT_H_

#include <optional>
#include <string>

#include "extensions/browser/pref_transformer_interface.h"

class PrefRegistrySimple;

namespace base {
class Value;
}

namespace blink::web_pref {
struct WebPreferences;
}

namespace content {
class WebContents;
}

namespace extensions {

// Firefox's browserSettings.contextMenuShowEvent, which mouse gesture add-ons
// set to "mouseup", so that a right-button stroke doesn't open the context
// menu when it starts. Unlike the other browserSettings
// (firefox_browser_settings.h), an add-on sets it, on desktop: PrefMapping maps
// it to this pref, which an add-on controls as it does Chromium's privacy
// settings, until its clear() or its removal. The pref is Blink's
// WebPreferences::context_menu_on_mouse_up, whose default it has.
inline constexpr char kFirefoxContextMenuOnMouseUp[] =
    "firefox_add_ons.context_menu_on_mouse_up";

void RegisterFirefoxContextMenuShowEventPref(PrefRegistrySimple* registry);

// The setting's "mouseup" and "mousedown" are the pref's true and false.
class FirefoxContextMenuShowEventTransformer : public PrefTransformerInterface {
 public:
  std::optional<base::Value> ExtensionToBrowserPref(
      const base::Value& extension_pref,
      std::string& error,
      bool& bad_message) override;
  std::optional<base::Value> BrowserToExtensionPref(
      const base::Value& browser_pref,
      bool is_incognito_profile) override;
};

// Gives the page the pref's value.
void SetFirefoxContextMenuShowEvent(content::WebContents& web_contents,
                                    blink::web_pref::WebPreferences& web_prefs);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_PREFERENCE_FIREFOX_CONTEXT_MENU_SHOW_EVENT_H_
