// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_SESSIONS_FIREFOX_SESSION_VALUES_H_
#define CHROME_BROWSER_SESSIONS_FIREFOX_SESSION_VALUES_H_

#include <map>
#include <string>
#include <string_view>

class BrowserWindowInterface;

namespace content {
class WebContents;
}

// Firefox add-ons (dubna's webextensions/README.md): the values that a Firefox
// add-on keeps with a tab or a window, sessions.setTabValue() and
// setWindowValue(). As in Firefox, they stay when a tab moves to another
// window, go with a duplicate of the tab, and come back with a closed tab or
// window that is reopened and with the last session.
//
// Chromium's session file and its list of closed tabs already save extra data
// per tab and window, strings by key; each value goes in there under a key of
// its own. One entry of the session file holds less than 64 KB, so a longer
// value is saved in several.
namespace firefox_session_values {

using ExtraData = std::map<std::string, std::string>;

// The longest key of an add-on's value, which is part of what the session saves
// for it.
inline constexpr size_t kMaxKeySize = 16 * 1024;

// An add-on's value as JSON, or empty for none.
std::string GetTabValue(const content::WebContents& tab,
                        std::string_view extension_id,
                        std::string_view key);
std::string GetWindowValue(const BrowserWindowInterface& window,
                           std::string_view extension_id,
                           std::string_view key);

// Sets an add-on's value and saves it in the session. An empty `json` removes
// it.
void SetTabValue(content::WebContents& tab,
                 std::string_view extension_id,
                 std::string_view key,
                 const std::string& json);
void SetWindowValue(BrowserWindowInterface& window,
                    std::string_view extension_id,
                    std::string_view key,
                    const std::string& json);

// All values, as extra data for the session or the list of closed tabs.
ExtraData GetTabExtraData(const content::WebContents& tab);
ExtraData GetWindowExtraData(const BrowserWindowInterface& window);

// Takes the values out of the extra data of a restored tab or window.
void RestoreTab(content::WebContents& tab, const ExtraData& extra_data);
void RestoreWindow(BrowserWindowInterface& window, const ExtraData& extra_data);

// For a tab whose contents are replaced when it is discarded.
void CopyTabValues(const content::WebContents& from, content::WebContents& to);

}  // namespace firefox_session_values

#endif  // CHROME_BROWSER_SESSIONS_FIREFOX_SESSION_VALUES_H_
