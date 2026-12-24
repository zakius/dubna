// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "content/public/browser/firefox_tab_zoom.h"

#include <utility>

#include "base/functional/callback.h"
#include "content/browser/renderer_host/render_widget_host_impl.h"
#include "content/browser/renderer_host/render_widget_host_view_base.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "mojo/public/cpp/bindings/callback_helpers.h"

namespace content {

void RunWhenFirefoxZoomArrived(WebContents& contents,
                               base::OnceClosure callback) {
  RenderWidgetHostImpl::From(
      contents.GetPrimaryMainFrame()->GetRenderWidgetHost())
      ->RunWhenFirefoxZoomArrived(std::move(callback));
}

void RenderWidgetHostImpl::RunWhenFirefoxZoomArrived(
    base::OnceClosure callback) {
  // As in SynchronizeVisualProperties(): the page gets its zoom when it starts.
  if (!renderer_widget_created_ || waiting_for_init_ || !view_) {
    std::move(callback).Run();
    return;
  }
  // The zoom may wait for the page to draw its last size, which a tab that
  // opened in the background does only when it is shown.
  SynchronizeVisualPropertiesIgnoringPendingAck();
  // The widget answers this after the zoom, as it got them in that order.
  blink_widget_->UpdateScreenRects(
      view_->GetViewBoundsWithoutTransform(),
      view_->GetBoundsInScreenWithoutTransform(),
      mojo::WrapCallbackWithDefaultInvokeIfNotRun(std::move(callback)));
}

}  // namespace content
