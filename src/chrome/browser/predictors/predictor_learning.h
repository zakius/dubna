// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_PREDICTORS_PREDICTOR_LEARNING_H_
#define CHROME_BROWSER_PREDICTORS_PREDICTOR_LEARNING_H_

#include "chrome/browser/preloading/preloading_prefs.h"
#include "chrome/browser/profiles/profile.h"
#include "components/history/core/common/pref_names.h"
#include "components/prefs/pref_service.h"

namespace predictors {

// Whether the loading predictor and the address bar's predictor may write down
// the sites `profile` visits and the text typed to get there. Only preloading
// uses what they learn, and it is a history of its own, so both the preloading
// setting and the saving of history have to be on. Battery and data saver,
// which pause preloading, don't count: they come and go.
inline bool MayLearn(Profile* profile) {
  const PrefService& prefs = *profile->GetPrefs();
  return prefetch::GetPreloadPagesState(prefs) !=
             prefetch::PreloadPagesState::kNoPreloading &&
         !prefs.GetBoolean(prefs::kSavingBrowserHistoryDisabled);
}

}  // namespace predictors

#endif  // CHROME_BROWSER_PREDICTORS_PREDICTOR_LEARNING_H_
