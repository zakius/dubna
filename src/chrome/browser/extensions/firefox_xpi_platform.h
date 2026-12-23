// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_FIREFOX_XPI_PLATFORM_H_
#define CHROME_BROWSER_EXTENSIONS_FIREFOX_XPI_PLATFORM_H_

#include <optional>
#include <string>

#include "base/functional/callback_forward.h"
#include "base/memory/scoped_refptr.h"

namespace network {
class SharedURLLoaderFactory;
}

// What the .xpi install (firefox_xpi_installer.h) asks the browser it runs in.
// Only on Android: tennessine defines it in its
// //chrome/browser/off_store_installs target. oganesson installs every add-on.
namespace extensions {

// Whether the add-on of `gecko_id`, whose .xpi is about to open its install
// prompt, may install: tennessine takes the add-ons that Firefox for Android
// runs. `has_gecko_android` says whether its manifest has
// browser_specific_settings.gecko_android. Calls `callback` with nothing when
// it may, or with the reason to show the user, at once or once a request
// through `url_loader_factory` is answered.
void CheckXpiAllowed(
    scoped_refptr<network::SharedURLLoaderFactory> url_loader_factory,
    const std::string& gecko_id,
    bool has_gecko_android,
    base::OnceCallback<void(std::optional<std::u16string>)> callback);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_FIREFOX_XPI_PLATFORM_H_
