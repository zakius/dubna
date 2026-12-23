// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_PREFERENCE_FIREFOX_PROXY_TRANSFORMER_H_
#define CHROME_BROWSER_EXTENSIONS_API_PREFERENCE_FIREFOX_PROXY_TRANSFORMER_H_

#include <optional>
#include <string>

#include "base/values.h"
#include "extensions/browser/pref_transformer_interface.h"

class PrefService;

namespace content {
class BrowserContext;
}

namespace extensions {

class Extension;

// Firefox's proxy.settings. Its value ({proxyType, http, socks, ...}) isn't
// Chromium's ({mode, rules, ...}), so a Firefox add-on's goes through this
// transformer, and a Chrome extension's through Chromium's
// ProxyPrefTransformer. Both write the same pref, so either sees what the
// other set.
//
// While an add-on listens to proxy.onRequest, the listener is asked first, and
// the manual proxies of this pref are the ones for its "no proxy of mine"
// (api/proxy_internal/firefox_proxy_config.h).
class FirefoxProxyTransformer : public PrefTransformerInterface {
 public:
  std::optional<base::Value> ExtensionToBrowserPref(
      const base::Value& extension_pref,
      std::string& error,
      bool& bad_message) override;
  std::optional<base::Value> BrowserToExtensionPref(
      const base::Value& browser_pref,
      bool is_incognito_profile) override;
};

// The transformer for `extension`'s value of a pref: FirefoxProxyTransformer
// for a Firefox add-on's proxy settings, else `chromium`, the pref's own.
PrefTransformerInterface* FirefoxSettingTransformer(
    const Extension& extension,
    const std::string& browser_pref,
    PrefTransformerInterface* chromium);

// Whether `value` is Chromium's form of proxy.settings: only that one has a
// `mode`. An add-on that takes this browser for Chrome by its extension URLs
// (FoxyProxy) sends it, so it is set as a Chrome extension's is.
bool IsChromiumProxyValue(const base::Value& value);

// Why a Firefox add-on can't use proxy.settings, as Firefox puts it; none for
// other settings and extensions. Reading and clearing them fails on Android
// only.
std::optional<std::string> FirefoxProxySettingsError(
    const Extension& extension,
    const std::string& pref_key,
    content::BrowserContext& context,
    bool is_set);

// onChange's details for a pref that changed, `details`, with the value in the
// form that `extension` knows.
base::DictValue FirefoxSettingChange(const Extension& extension,
                                     const PrefService& prefs,
                                     const std::string& browser_pref,
                                     base::DictValue details);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_PREFERENCE_FIREFOX_PROXY_TRANSFORMER_H_
