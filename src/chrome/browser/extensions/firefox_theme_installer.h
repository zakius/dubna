// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_FIREFOX_THEME_INSTALLER_H_
#define CHROME_BROWSER_EXTENSIONS_FIREFOX_THEME_INSTALLER_H_

#include <string>

#include "base/functional/callback_forward.h"

class GURL;
class Profile;

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): downloads the .xpi at
// `url` for management.install(), checks that it has `hash` ("sha256:…") unless
// that is empty, and installs it with InstallXpiTheme(). `done` gets the
// theme's Gecko ID, or an empty one when it didn't install.
void DownloadAndInstallFirefoxTheme(
    Profile* profile,
    const GURL& url,
    const std::string& hash,
    base::OnceCallback<void(const std::string&)> done);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_FIREFOX_THEME_INSTALLER_H_
