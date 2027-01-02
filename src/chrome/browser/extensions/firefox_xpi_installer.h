// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_FIREFOX_XPI_INSTALLER_H_
#define CHROME_BROWSER_EXTENSIONS_FIREFOX_XPI_INSTALLER_H_

#include <string>
#include <vector>

#include "base/functional/callback_forward.h"
#include "base/memory/scoped_refptr.h"
#include "extensions/common/extension_id.h"

class Profile;

namespace base {
class FilePath;
class Version;
}  // namespace base

namespace content {
class BrowserContext;
}

namespace download {
class DownloadItem;
}

namespace extensions {

class Extension;
class InstallPromptData;

// Firefox add-ons (dubna's webextensions/README.md): when `item` is a
// Firefox add-on, a .xpi, downloaded after a user gesture, installs it and
// returns true. A valid AMO signature (firefox_xpi_signature.h) has a
// certificate whose common name is the add-on's ID: the Gecko ID in its
// manifest has to be that one, and one without a Gecko ID takes it. An
// unsigned .xpi, with neither META-INF/mozilla.rsa nor META-INF/cose.sig,
// installs too, with its Gecko ID, after a warning in the install prompt, as
// Firefox installs it with xpinstall.signatures.required set to false; one
// without a Gecko ID has no ID, as in Firefox. It doesn't install over an
// installed add-on of its ID that isn't from an unsigned .xpi: a site could
// otherwise take that add-on's ID and storage. And as in Firefox, a theme and
// another add-on don't take each other's place, in an update neither. Both are
// checked before the install prompt opens and again when the install happens,
// after the user accepts it (CrxInstaller's install check). It installs packed
// after the install prompt, with the ID from its Gecko ID, as a .crx from
// another site does when the user allows it. On Android only what Firefox for
// Android runs gets that far (firefox_xpi_platform.h). One that fails, a broken
// signature among them, gets a load error, with Firefox's reason: loading it
// unpacked would skip the prompt.
//
// From a private window, as in Firefox, it installs for the normal profile of
// `profile`, without access to private windows, which only the user gives, and
// the .xpi is deleted.
bool InstallXpiDownload(Profile* profile, const download::DownloadItem& item);

// Installs the .xpi at `xpi` as the update to `version` of the installed
// add-on of `gecko_id` (firefox_amo_updater.h), without a prompt, once it
// passes InstallXpiDownload()'s checks. It needs a valid AMO signature for
// `gecko_id`, also over an add-on from an unsigned .xpi, and exactly
// `version`. Without `install_immediately` it waits until the add-on is idle.
//
// One that needs more permissions than the user granted, and than those of
// `accepted`, doesn't install: `needs_permissions` gets it, and the installed
// version stays on. `accepted` is the new version whose permissions the user
// has just accepted, or null; only with it are permissions granted. When the
// installed version is off for the same reason, such an update installs as
// Chromium's own do, and leaves the add-on disabled until the user accepts.
//
// Calls `done` once it installed, waits or failed, unless `profile` goes away;
// the caller then deletes `xpi`.
void InstallXpiUpdate(
    Profile* profile,
    const base::FilePath& xpi,
    const std::string& gecko_id,
    const base::Version& version,
    bool install_immediately,
    scoped_refptr<const Extension> accepted,
    base::OnceCallback<void(scoped_refptr<const Extension>)> needs_permissions,
    base::OnceClosure done);

// Installs the .xpi at `xpi`, if it is a static theme, for management.install()
// (firefox_theme_installer.h), once it passes InstallXpiDownload()'s checks and
// the user accepts the install prompt. The theme then takes the current one's
// place. Any other add-on is refused before the prompt: one with a key that a
// theme doesn't have, such as background or permissions, and a theme with
// theme_experiment, whose style sheets are for Firefox's own interface.
//
// `done` gets the theme's Gecko ID, or an empty one when it didn't install,
// unless `profile` goes away; the caller then deletes `xpi`.
void InstallXpiTheme(Profile* profile,
                     const base::FilePath& xpi,
                     base::OnceCallback<void(const std::string&)> done);

// Adds the warning of an unsigned .xpi that InstallXpiDownload() installs to
// its install prompt, before the permissions: Mozilla hasn't checked the
// add-on, so it should come only from a source the user trusts. Nothing for
// another `extension` or prompt. ExtensionInstallPrompt calls it as it fills
// `prompt`.
void AddUnsignedXpiWarning(const Extension* extension,
                           InstallPromptData& prompt);

// Adds to `warnings`, the runtime warnings chrome://extensions shows for an
// add-on, that it is not verified when it was installed from an unsigned
// .xpi, as Firefox's add-ons manager says.
void AddUnverifiedXpiWarning(content::BrowserContext* context,
                             const ExtensionId& extension_id,
                             std::vector<std::string>& warnings);

// Whether the download `item`, saved as `filename`, is a .xpi that
// InstallXpiDownload() will install, so the browser doesn't ask where to save
// it: Firefox installs a .xpi from a link without asking, and Android asks
// where to save every download by default. A "Save link as" download is not.
bool IsXpiInstall(Profile* profile,
                  const download::DownloadItem& item,
                  const base::FilePath& filename);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_FIREFOX_XPI_INSTALLER_H_
