// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_TAB_SHARING_H_
#define CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_TAB_SHARING_H_

#include <vector>

#include "base/functional/callback.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "chrome/browser/media/webrtc/media_stream_capture_indicator.h"
#include "chrome/common/extensions/api/tabs.h"

namespace content {
class WebContents;
}  // namespace content

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): Firefox's
// tab.sharingState, what the tab's page captures: the camera, the microphone,
// and a "Screen", a "Window" or, for another tab, "Browser". It comes from what
// Chromium's own tab icons show.
api::tabs::SharingState GetFirefoxSharingState(content::WebContents& contents);

// Whether the tab matches `camera`, `microphone` and `screen` of tabs.query().
bool MatchesFirefoxSharing(
    content::WebContents& contents,
    const api::tabs::Query::Params::QueryInfo& query_info);

// Runs `callback` with each tab's contents, of any profile, whose sharing state
// changed. A page that starts or stops several captures at once, such as the
// camera with the microphone, counts as one change, as in Firefox: Chromium
// announces each device by itself, so the callback runs in a task after them.
class FirefoxSharingObserver : public MediaStreamCaptureIndicator::Observer {
 public:
  explicit FirefoxSharingObserver(
      base::RepeatingCallback<void(content::WebContents&)> callback);
  FirefoxSharingObserver(const FirefoxSharingObserver&) = delete;
  FirefoxSharingObserver& operator=(const FirefoxSharingObserver&) = delete;
  ~FirefoxSharingObserver() override;

 private:
  // MediaStreamCaptureIndicator::Observer:
  void OnIsCapturingVideoChanged(content::WebContents* contents,
                                 bool is_capturing_video) override;
  void OnIsCapturingAudioChanged(content::WebContents* contents,
                                 bool is_capturing_audio) override;
  void OnIsCapturingTabChanged(content::WebContents* contents,
                               bool is_capturing_tab) override;
  void OnIsCapturingWindowChanged(content::WebContents* contents,
                                  bool is_capturing_window) override;
  void OnIsCapturingDisplayChanged(content::WebContents* contents,
                                   bool is_capturing_display) override;

  void Changed(content::WebContents& contents);
  void Send();

  const base::RepeatingCallback<void(content::WebContents&)> callback_;

  // Those that Send() will run the callback with. It is posted while there are
  // any.
  std::vector<base::WeakPtr<content::WebContents>> changed_;

  base::ScopedObservation<MediaStreamCaptureIndicator,
                          MediaStreamCaptureIndicator::Observer>
      observation_{this};
  base::WeakPtrFactory<FirefoxSharingObserver> weak_factory_{this};
};

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_TAB_SHARING_H_
