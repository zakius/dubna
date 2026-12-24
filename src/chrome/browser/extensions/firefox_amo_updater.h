// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_FIREFOX_AMO_UPDATER_H_
#define CHROME_BROWSER_EXTENSIONS_FIREFOX_AMO_UPDATER_H_

#include <set>
#include <string>
#include <vector>

#include "base/functional/callback_forward.h"
#include "chrome/browser/extensions/updater/extension_updater.h"
#include "extensions/common/extension_id.h"

class Profile;

namespace content {
class BrowserContext;
}

// Firefox add-ons (dubna's webextensions/README.md): an add-on installed from
// a .xpi updates from addons.mozilla.org (AMO), as in Firefox, or from the
// server that its manifest names in gecko.update_url
// (firefox_update_manifest.h). AMO gets the add-on's Gecko ID and nothing
// about the user: no cookies, and no Accept-Language of the user's; an
// add-on's own server gets only the request. AMO's answer names the current
// version and its .xpi, which has to come from AMO too, also after redirects;
// an add-on's own server and its files need https throughout. A higher version
// installs as firefox_xpi_installer.h says, from either only with AMO's
// signature, which add-ons that AMO doesn't list have too.
//
// An update that needs permissions the user hasn't granted doesn't install:
// the installed version stays on, and a notice asks the user
// (firefox_update_notice.h, and Android's firefox_update_notice_android.h).
// Accepting checks for the update again and installs it if it needs no more
// than the notice said. Refusing leaves that version out until the user asks
// for updates. The browser forgets a notice when it closes, and the next check
// brings it back, on Android at most once a day.
//
// ExtensionUpdater runs the checks, with those of Chrome Web Store extensions.
// The ones the user didn't ask for follow browser traffic's own row,
// Row::kFirefoxExtensions.
namespace extensions {

class Extension;

// For ExtensionUpdater::CheckNow(). Takes the Firefox add-ons out of `ids`,
// the extensions that a check with `params` covers: Chromium's update
// protocols deliver a .crx, which no Firefox add-on can take. `ids` has no
// unpacked add-on. Asks about each that it may update, and returns those;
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

// Adds to `warnings`, the runtime warnings chrome://extensions shows for
// `installed`, that an update of it waits for the user to accept its
// permissions. On Android it also shows the notice's message again, as the page
// has no other way to accept.
void AddWaitingUpdateWarning(content::BrowserContext* context,
                             const Extension& installed,
                             std::vector<std::string>& warnings);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_FIREFOX_AMO_UPDATER_H_
