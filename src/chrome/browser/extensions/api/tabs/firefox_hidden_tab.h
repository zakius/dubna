// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_HIDDEN_TAB_H_
#define CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_HIDDEN_TAB_H_

#include <map>
#include <string>

#include "base/callback_list.h"
#include "base/functional/callback_forward.h"
#include "extensions/common/extension_id.h"

namespace content {
class WebContents;
}  // namespace content

namespace tabs {
class TabInterface;
}  // namespace tabs

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): the tabs that an add-on
// hid with tabs.hide(). A hidden tab stays open, loaded and at its index in
// its window's tab strip model, so every index an API gives counts it. What
// lists tabs for the user leaves it out by asking IsFirefoxHiddenTab(), the
// only place that knows. As in Firefox, a hidden tab shows again:
//
// - when an add-on calls tabs.show(), which need not be the one that hid it,
// - when it becomes the active tab or is pinned,
// - when the add-on that hid it is disabled or uninstalled, or updated to a
//   version without the tabHide permission.
//
// The tabs of a split view are hidden and shown together. If one of them can't
// be hidden, the other leaves the split view and hides alone.

bool IsFirefoxHiddenTab(const tabs::TabInterface& tab);

// Hides `tab` for the add-on `extension_id`. Returns false for a tab that is
// hidden already, and for one that Firefox doesn't hide: the active tab, a
// pinned one, and one that uses the camera or the microphone or shares the
// screen.
bool HideFirefoxTab(tabs::TabInterface& tab, const ExtensionId& extension_id);

// Shows `tab` again. Does nothing for a tab that isn't hidden.
void ShowFirefoxTab(tabs::TabInterface& tab);

// Runs `callback` with each tab, of any profile, that was just hidden or
// shown.
base::CallbackListSubscription AddFirefoxHiddenTabCallback(
    base::RepeatingCallback<void(tabs::TabInterface*)> callback);

// What a saved session and a closed window keep of a hidden tab: the add-on
// that hid it. Empty for other tabs.
std::map<std::string, std::string> FirefoxHiddenTabSessionData(
    const tabs::TabInterface& tab);

// Hides the restored tab of `contents` if `session_data` says that it was
// hidden, and the add-on that hid it may still hide tabs. The tab is in its
// window already.
void RestoreFirefoxHiddenTab(
    content::WebContents& contents,
    const std::map<std::string, std::string>& session_data);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_HIDDEN_TAB_H_
