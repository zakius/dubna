// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/firefox_view_zoom.h"

#include <algorithm>
#include <vector>

#include "chrome/browser/extensions/extension_view_host.h"
#include "components/zoom/page_zoom.h"
#include "content/public/browser/host_zoom_map.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "third_party/blink/public/common/page/page_zoom.h"

namespace extensions {

std::optional<double> FirefoxViewZoomLevel(content::WebContents& contents) {
  const content::GlobalRenderFrameHostId frame_id =
      contents.GetPrimaryMainFrame()->GetGlobalId();
  if (!content::HostZoomMap::GetForWebContents(&contents)
           ->UsesTemporaryZoomLevel(frame_id)) {
    return std::nullopt;
  }
  return content::HostZoomMap::GetZoomLevel(&contents, frame_id);
}

void SetFirefoxViewZoomLevel(content::WebContents& contents,
                             content::RenderFrameHost& frame,
                             double zoom_level) {
  content::HostZoomMap::GetForWebContents(&contents)->SetTemporaryZoomLevel(
      frame.GetGlobalId(), zoom_level);
}

void ExtensionViewHost::ContentsZoomChange(bool zoom_in) {
  if (!extension() || !IsFirefoxAddOn(*extension())) {
    return;
  }
  content::WebContents& contents = *host_contents();
  content::RenderFrameHost& frame = *contents.GetPrimaryMainFrame();
  const double level =
      content::HostZoomMap::GetZoomLevel(&contents, frame.GetGlobalId());
  // The steps of a tab's zoom, in their order.
  std::vector<double> steps = zoom::PageZoom::PresetZoomLevels(level);
  if (!zoom_in) {
    std::ranges::reverse(steps);
  }
  const auto next = std::ranges::find_if(steps, [&](double step) {
    return (zoom_in ? step > level : step < level) &&
           !blink::ZoomValuesEqual(step, level);
  });
  if (next != steps.end()) {
    SetFirefoxViewZoomLevel(contents, frame, *next);
  }
}

}  // namespace extensions
