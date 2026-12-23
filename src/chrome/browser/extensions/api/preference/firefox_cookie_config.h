// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_PREFERENCE_FIREFOX_COOKIE_CONFIG_H_
#define CHROME_BROWSER_EXTENSIONS_API_PREFERENCE_FIREFOX_COOKIE_CONFIG_H_

#include <string>
#include <vector>

#include "base/values.h"

class PrefService;
class Profile;

namespace extensions {

// Firefox's privacy.websites.cookieConfig, {behavior, nonPersistentCookies}, in
// this browser's cookie settings: whether third-party cookies are blocked, and
// the default for a site's cookies. Firefox's behaviors that block only some
// third-party cookies (allow_visited, reject_trackers and
// reject_trackers_and_partition_foreign) have no equal here: they block all
// third-party cookies, so that an add-on's user is never less protected than
// get() says, and get() gives the add-on's behavior back.
base::DictValue FirefoxCookieConfig(Profile& profile);

// The prefs that an add-on's set() changes, the one that tells who controls the
// setting first.
std::vector<std::string> FirefoxCookieConfigPrefs();

// What those prefs are for an add-on's value, a dictionary.
std::vector<base::Value> FirefoxCookieConfigPrefValues(
    const PrefService& prefs,
    const base::DictValue& config);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_PREFERENCE_FIREFOX_COOKIE_CONFIG_H_
