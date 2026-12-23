// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_RENDERER_FIREFOX_PEER_CONNECTION_H_
#define CHROME_RENDERER_FIREFOX_PEER_CONNECTION_H_

#include <stdint.h>

#include "base/memory/raw_ref.h"
#include "content/public/renderer/render_frame_observer.h"
#include "v8/include/v8-forward.h"

class ChromeRenderThreadObserver;

// Firefox add-ons (dubna's webextensions/README.md): while an add-on has
// privacy.network.peerConnectionEnabled off, a frame's new script contexts
// have no RTCPeerConnection, as with Firefox's media.peerconnection.enabled:
// before any script runs in them, so a page can't keep the constructor, also
// not from a frame it adds. A page that was open keeps WebRTC until it loads
// again, as in Firefox.
class FirefoxPeerConnection : public content::RenderFrameObserver {
 public:
  // `thread_observer` lives as long as the renderer.
  FirefoxPeerConnection(content::RenderFrame* render_frame,
                        const ChromeRenderThreadObserver& thread_observer);
  ~FirefoxPeerConnection() override;

  // content::RenderFrameObserver:
  void DidCreateScriptContext(v8::Local<v8::Context> context,
                              int32_t world_id) override;
  void OnDestruct() override;

 private:
  const raw_ref<const ChromeRenderThreadObserver> thread_observer_;
};

#endif  // CHROME_RENDERER_FIREFOX_PEER_CONNECTION_H_
