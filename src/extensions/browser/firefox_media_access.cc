// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/firefox_media_access.h"

#include "content/public/browser/media_stream_request.h"
#include "content/public/browser/render_frame_host.h"
#include "extensions/browser/extension_host.h"
#include "extensions/browser/firefox_web_page_host.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/mojom/view_type.mojom.h"
#include "third_party/blink/public/common/mediastream/media_stream_request.h"
#include "third_party/blink/public/mojom/mediastream/media_stream.mojom.h"

namespace extensions {

bool RefusesFirefoxMediaRequest(ExtensionHost& host,
                                const content::MediaStreamRequest& request) {
  if (ShowsFirefoxWebPage(host)) {
    return true;
  }
  if (!host.extension() || !IsFirefoxAddOn(*host.extension())) {
    return false;
  }
  if (host.extension_host_type() == mojom::ViewType::kExtensionBackgroundPage) {
    return true;
  }
  if (host.extension_host_type() != mojom::ViewType::kExtensionPopup) {
    return false;
  }

  content::RenderFrameHost* const frame = content::RenderFrameHost::FromID(
      request.render_process_id, request.render_frame_id);
  if (!frame) {
    return true;
  }
  // Only the camera and microphone have a permission that lasts. The screen is
  // picked in a dialog each time.
  for (const blink::mojom::MediaStreamType type :
       {request.audio_type, request.video_type}) {
    if (blink::IsDeviceMediaType(type) &&
        !host.CheckMediaAccessPermission(frame, request.url_origin, type)) {
      return true;
    }
  }
  return false;
}

}  // namespace extensions
