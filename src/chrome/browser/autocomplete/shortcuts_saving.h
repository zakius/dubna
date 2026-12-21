// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_AUTOCOMPLETE_SHORTCUTS_SAVING_H_
#define CHROME_BROWSER_AUTOCOMPLETE_SHORTCUTS_SAVING_H_

#include "chrome/browser/profiles/profile.h"
#include "components/history/core/common/pref_names.h"
#include "components/prefs/pref_service.h"

// Whether the address bar may write down what was typed in it and the address
// it opened (the profile's Shortcuts database). That is history, so it is
// written only while history is saved.
inline bool MaySaveShortcuts(Profile* profile) {
  return !profile->GetPrefs()->GetBoolean(prefs::kSavingBrowserHistoryDisabled);
}

#endif  // CHROME_BROWSER_AUTOCOMPLETE_SHORTCUTS_SAVING_H_
