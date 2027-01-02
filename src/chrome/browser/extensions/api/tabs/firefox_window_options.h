// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_WINDOW_OPTIONS_H_
#define CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_WINDOW_OPTIONS_H_

#include <optional>
#include <string>
#include <vector>

#include "base/values.h"
#include "chrome/common/extensions/api/windows.h"
#include "extensions/common/mojom/context_type.mojom-forward.h"

class BrowserWindowInterface;
class ExtensionFunction;
class GURL;
class Profile;

namespace blink::web_pref {
struct WebPreferences;
}

namespace content {
class WebContents;
}

namespace gfx {
class Rect;
}

namespace extensions {

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): what windows.create(),
// windows.update() and a Window do differently in Firefox (ext-windows.js).
// Each function does nothing for another extension.

// Firefox's error for a windows.create() of a private window by an add-on that
// the user didn't allow in private windows, before `function` makes the private
// profile. Chromium opens the window and gives the extension null for it.
std::optional<std::string> CheckFirefoxPrivateWindow(
    const ExtensionFunction& function,
    const std::optional<api::windows::Create::Params::CreateData>& create_data);

// Before `function`, windows.create(), makes a window with `create_data` for
// `urls`:
//
// - Gives Firefox's error for a tabId together with a url or with
//   allowScriptsToClose.
// - Gives Firefox's error for a list of URLs with a page of another add-on that
//   isn't among its web_accessible_resources. Firefox opens such a page when it
//   is the only URL, as a string, and so does this browser.
// - A window without a URL opens the home page of a Firefox add-on that the
//   user kept in `window_profile`, the new window's (firefox_page_overrides.h);
//   a private window has none. Without one, a popup without a URL gets the new
//   tab page: Chromium makes a window without any tab.
// - A `left` or `top` that puts the window off the screen moves onto it. If
//   only one of them is there, the other is 10 pixels from the last focused
//   normal window's.
std::optional<std::string> PrepareFirefoxWindow(
    const ExtensionFunction& function,
    Profile& window_profile,
    std::optional<api::windows::Create::Params::CreateData>& create_data,
    std::vector<GURL>& urls);

// Applies allowScriptsToClose and titlePreface to `window`, which
// windows.create() made and which has its tabs for `urls`.
void SetUpFirefoxWindow(
    const Extension* extension,
    const std::optional<api::windows::Create::Params::CreateData>& create_data,
    const std::vector<GURL>& urls,
    BrowserWindowInterface& window);

// Moves `bounds`, which windows.update() is about to give a window, onto the
// screen, where Chromium refuses the call. A new size alone doesn't move a
// window that is at least half visible.
void MoveFirefoxWindowOntoScreen(
    const Extension* extension,
    const api::windows::Update::Params::UpdateInfo& update_info,
    gfx::Rect& bounds);

// Puts `title_preface`, if there is one, before the title of `window`.
void SetFirefoxTitlePreface(const Extension* extension,
                            const std::optional<std::string>& title_preface,
                            BrowserWindowInterface& window);

// Adds `title` to `value`, the Window object of `window`, if `extension` may
// see the title of its active tab.
void AddFirefoxWindowTitle(const Extension* extension,
                           mojom::ContextType context,
                           BrowserWindowInterface& window,
                           base::DictValue& value);

// Lets the scripts of `contents` close it if allowScriptsToClose says so,
// whatever page it shows by now.
void SetFirefoxScriptsMayClose(content::WebContents& contents,
                               blink::web_pref::WebPreferences& preferences);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_WINDOW_OPTIONS_H_
