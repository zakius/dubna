// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_BROWSER_TRAFFIC_KEY_SYSTEM_REQUESTS_H_
#define CHROME_BROWSER_BROWSER_TRAFFIC_KEY_SYSTEM_REQUESTS_H_

#include "mojo/public/cpp/bindings/pending_receiver.h"
#include "third_party/blink/public/mojom/browser_traffic/key_system_requests.mojom.h"

namespace content {
class RenderFrameHost;
}  // namespace content

namespace browser_traffic {

// The key systems a frame's page asks for (the EME API). A request for
// Widevine is the DRM row's need (OnPageAsksForWidevine()); other key systems,
// and chrome://media-internals, which reads the CDM registry itself, aren't.
void BindKeySystemRequests(
    content::RenderFrameHost* frame,
    mojo::PendingReceiver<blink::mojom::KeySystemRequests> receiver);

}  // namespace browser_traffic

#endif  // CHROME_BROWSER_BROWSER_TRAFFIC_KEY_SYSTEM_REQUESTS_H_
