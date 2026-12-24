// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_API_RUNTIME_FIREFOX_RUNTIME_API_H_
#define EXTENSIONS_BROWSER_API_RUNTIME_FIREFOX_RUNTIME_API_H_

#include <string>

#include "base/values.h"
#include "extensions/browser/extension_function.h"
#include "extensions/common/extension_id.h"

class PrefRegistrySimple;

namespace content {
class BrowserContext;
}

namespace extensions {

class Extension;

// The add-ons that runtime.getBrowserInfo() tells they run in Firefox, by
// Gecko ID or extension ID, besides the ones dubna lists: a profile pref,
// edited by hand when an add-on works only so.
inline constexpr char kFirefoxNamedAddOns[] = "firefox_add_ons.named_firefox";

void RegisterFirefoxRuntimePrefs(PrefRegistrySimple* registry);

// Makes `details`, runtime.onInstalled's for the extension `id`, Firefox's when
// that is a Firefox add-on: `temporary` tells whether it is loaded unpacked,
// and the reason for a new browser version is "browser_update".
void AddFirefoxInstallDetails(content::BrowserContext& context,
                              const ExtensionId& id,
                              base::DictValue& details);

// Firefox's error for runtime.openOptionsPage() when `extension`, a Firefox
// add-on, has no options page. Otherwise empty.
std::string FirefoxOptionsPageError(const Extension& extension);

// Firefox's error for the `url` that runtime.setUninstallURL() doesn't take
// from `extension`, a Firefox add-on. Empty for a URL it takes and for other
// extensions.
std::string FirefoxUninstallUrlError(const Extension& extension,
                                     const std::string& url);

// Firefox's runtime.getBrowserInfo(). Its histogram value is UNKNOWN, so that
// the upstreams' additions to that enum can't conflict with it.
class RuntimeGetBrowserInfoFunction : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("runtime.getBrowserInfo", UNKNOWN)

 protected:
  ~RuntimeGetBrowserInfoFunction() override = default;
  ResponseAction Run() override;
};

}  // namespace extensions

#endif  // EXTENSIONS_BROWSER_API_RUNTIME_FIREFOX_RUNTIME_API_H_
