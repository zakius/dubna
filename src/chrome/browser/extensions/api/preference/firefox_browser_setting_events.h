// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_PREFERENCE_FIREFOX_BROWSER_SETTING_EVENTS_H_
#define CHROME_BROWSER_EXTENSIONS_API_PREFERENCE_FIREFOX_BROWSER_SETTING_EVENTS_H_

#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "base/containers/span.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/values.h"
#include "components/prefs/pref_change_registrar.h"

class Profile;

namespace extensions {

// Fires onChange of the settings in firefox_browser_settings.h.
// PreferenceEventRouter, which owns this, does it for PrefMapping's settings,
// where a pref is one setting's alone.
class FirefoxBrowserSettingEvents {
 public:
  explicit FirefoxBrowserSettingEvents(Profile* profile);
  FirefoxBrowserSettingEvents(const FirefoxBrowserSettingEvents&) = delete;
  FirefoxBrowserSettingEvents& operator=(const FirefoxBrowserSettingEvents&) =
      delete;
  ~FirefoxBrowserSettingEvents();

  // The keys of the settings (firefox_browser_settings.h) that change.
  static base::span<const std::string_view> Keys();

  // The names of the events, for EventRouter::RegisterObserver().
  static std::vector<std::string> EventNames();

  // Fires the setting's onChange soon: once, however often this is called until
  // then.
  void Fire(const std::string& key);

 private:
  void Dispatch(const std::string& key);

  const raw_ptr<Profile> profile_;
  PrefChangeRegistrar registrar_;
  // Settings with an event on its way: set() of one with two prefs is one
  // change.
  std::set<std::string> pending_;
  // The last values of the read-only settings, whose prefs also change without
  // a new value.
  std::map<std::string, base::Value> read_only_values_;
  base::WeakPtrFactory<FirefoxBrowserSettingEvents> weak_factory_{this};
};

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_PREFERENCE_FIREFOX_BROWSER_SETTING_EVENTS_H_
