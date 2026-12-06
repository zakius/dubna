// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/browser_traffic/key_system_requests.h"

#include <memory>
#include <string>
#include <utility>

#include "chrome/browser/browser_traffic/browser_traffic_monitor.h"
#include "content/public/browser/global_routing_id.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "media/base/key_system_names.h"
#include "mojo/public/cpp/bindings/self_owned_receiver.h"
#include "third_party/widevine/cdm/widevine_cdm_common.h"

namespace browser_traffic {

namespace {

class KeySystemRequests : public blink::mojom::KeySystemRequests {
 public:
  explicit KeySystemRequests(content::GlobalRenderFrameHostId frame)
      : frame_(frame) {}

  // blink::mojom::KeySystemRequests:
  void Requested(const std::string& key_system,
                 RequestedCallback callback) override {
    // Widevine's own and its sub key systems, as
    // "com.widevine.alpha.experiment".
    content::RenderFrameHost* frame =
        content::RenderFrameHost::FromID(frame_);
    if (frame && (key_system == kWidevineKeySystem ||
                  media::IsSubKeySystemOf(key_system, kWidevineKeySystem))) {
      OnPageAsksForWidevine(content::WebContents::FromRenderFrameHost(frame));
    }
    std::move(callback).Run();
  }

 private:
  const content::GlobalRenderFrameHostId frame_;
};

}  // namespace

void BindKeySystemRequests(
    content::RenderFrameHost* frame,
    mojo::PendingReceiver<blink::mojom::KeySystemRequests> receiver) {
  mojo::MakeSelfOwnedReceiver(
      std::make_unique<KeySystemRequests>(frame->GetGlobalId()),
      std::move(receiver));
}

}  // namespace browser_traffic
