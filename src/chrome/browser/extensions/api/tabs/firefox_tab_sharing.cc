// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/tabs/firefox_tab_sharing.h"

#include <set>
#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/memory/scoped_refptr.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/browser/media/webrtc/media_capture_devices_dispatcher.h"
#include "content/public/browser/web_contents.h"

namespace extensions {

namespace {

scoped_refptr<MediaStreamCaptureIndicator> Indicator() {
  return MediaCaptureDevicesDispatcher::GetInstance()
      ->GetMediaStreamCaptureIndicator();
}

}  // namespace

api::tabs::SharingState GetFirefoxSharingState(content::WebContents& contents) {
  scoped_refptr<MediaStreamCaptureIndicator> indicator = Indicator();
  api::tabs::SharingState state;
  state.camera = indicator->IsCapturingVideo(&contents);
  state.microphone = indicator->IsCapturingAudio(&contents);
  // Of several, the one that Firefox names.
  if (indicator->IsCapturingDisplay(&contents)) {
    state.screen = "Screen";
  } else if (indicator->IsCapturingWindow(&contents)) {
    state.screen = "Window";
  } else if (indicator->IsCapturingTab(&contents)) {
    state.screen = "Browser";
  }
  return state;
}

bool MatchesFirefoxSharing(
    content::WebContents& contents,
    const api::tabs::Query::Params::QueryInfo& query_info) {
  if (!query_info.camera && !query_info.microphone && !query_info.screen) {
    return true;
  }
  const api::tabs::SharingState state = GetFirefoxSharingState(contents);
  if (query_info.camera.value_or(state.camera) != state.camera ||
      query_info.microphone.value_or(state.microphone) != state.microphone) {
    return false;
  }
  if (!query_info.screen) {
    return true;
  }
  if (query_info.screen->as_boolean) {
    return *query_info.screen->as_boolean == state.screen.has_value();
  }
  return state.screen ==
         api::tabs::ToString(query_info.screen->as_shared_screen);
}

FirefoxSharingObserver::FirefoxSharingObserver(
    base::RepeatingCallback<void(content::WebContents&)> callback)
    : callback_(std::move(callback)) {
  observation_.Observe(Indicator().get());
}

FirefoxSharingObserver::~FirefoxSharingObserver() = default;

void FirefoxSharingObserver::OnIsCapturingVideoChanged(
    content::WebContents* contents,
    bool is_capturing_video) {
  Changed(*contents);
}

void FirefoxSharingObserver::OnIsCapturingAudioChanged(
    content::WebContents* contents,
    bool is_capturing_audio) {
  Changed(*contents);
}

void FirefoxSharingObserver::OnIsCapturingTabChanged(
    content::WebContents* contents,
    bool is_capturing_tab) {
  Changed(*contents);
}

void FirefoxSharingObserver::OnIsCapturingWindowChanged(
    content::WebContents* contents,
    bool is_capturing_window) {
  Changed(*contents);
}

void FirefoxSharingObserver::OnIsCapturingDisplayChanged(
    content::WebContents* contents,
    bool is_capturing_display) {
  Changed(*contents);
}

void FirefoxSharingObserver::Changed(content::WebContents& contents) {
  // A tab that closes sends no update.
  if (contents.IsBeingDestroyed()) {
    return;
  }
  if (changed_.empty()) {
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&FirefoxSharingObserver::Send,
                                  weak_factory_.GetWeakPtr()));
  }
  // A frame's contents can be its own, inside the tab's.
  changed_.push_back(contents.GetOutermostWebContents()->GetWeakPtr());
}

void FirefoxSharingObserver::Send() {
  std::set<content::WebContents*> sent;
  for (const base::WeakPtr<content::WebContents>& contents :
       std::exchange(changed_, {})) {
    if (contents && sent.insert(contents.get()).second) {
      callback_.Run(*contents);
    }
  }
}

}  // namespace extensions
