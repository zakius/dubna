// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_FIREFOX_AMO_UPDATER_H_
#define CHROME_BROWSER_EXTENSIONS_FIREFOX_AMO_UPDATER_H_

#include <set>

#include "base/functional/callback_forward.h"
#include "chrome/browser/extensions/updater/extension_updater.h"
#include "extensions/common/extension_id.h"

class Profile;

// Firefox add-ons (dubna's webextensions/README.md): an add-on installed from
// a .xpi updates from addons.mozilla.org (AMO), as in Firefox, unless its
// manifest has a gecko.update_url. AMO gets the add-on's Gecko ID and nothing
// about the user: no cookies, and no Accept-Language of the user's. Its answer
// names the current version and its .xpi, which has to come from AMO too, also
// after redirects. A higher version installs as firefox_xpi_installer.h says.
//
// ExtensionUpdater runs the checks, with those of Chrome Web Store extensions.
// The ones the user didn't ask for follow browser traffic's own row,
// Row::kFirefoxExtensions.
namespace extensions {

// For ExtensionUpdater::CheckNow(). Takes the Firefox add-ons out of `ids`,
// the extensions that a check with `params` covers: Chromium's update
// protocols deliver a .crx, which no Firefox add-on can take. `ids` has no
// unpacked add-on. Asks AMO about each that it may update, and returns those;
// `done` runs for each of them, later, once it has updated or won't.
std::set<ExtensionId> CheckFirefoxAddOns(
    Profile* profile,
    const ExtensionUpdater::CheckParams& params,
    std::set<ExtensionId>& ids,
    base::RepeatingCallback<void(const ExtensionId&)> done);

// Posts ExtensionUpdater's scheduled check for the Firefox add-ons alone, for
// when browser traffic's Extensions row is On request and leaves out the check
// of every extension.
void CheckFirefoxAddOnsSoon(Profile* profile);

// The user asks for the updates, in browser traffic's settings: checks now,
// whatever the row says. `done` runs once the updates are installed.
void UpdateFirefoxAddOnsNow(Profile* profile, base::OnceClosure done);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_FIREFOX_AMO_UPDATER_H_
