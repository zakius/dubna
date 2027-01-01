// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "third_party/blink/renderer/core/frame/firefox_canvas.h"

#include "base/auto_reset.h"
#include "third_party/blink/public/web/web_firefox_canvas.h"
#include "third_party/blink/renderer/core/frame/local_frame.h"
#include "third_party/blink/renderer/core/frame/local_frame_view.h"
#include "third_party/blink/renderer/core/layout/layout_view.h"
#include "third_party/blink/renderer/core/paint/fragment_data.h"
#include "third_party/blink/renderer/core/paint/paint_flags.h"
#include "third_party/blink/renderer/core/style/firefox_draws_window.h"
#include "third_party/blink/renderer/platform/graphics/paint/cull_rect.h"
#include "third_party/blink/renderer/platform/graphics/paint/paint_record_builder.h"
#include "third_party/blink/renderer/platform/wtf/wtf.h"
#include "ui/gfx/geometry/rect.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"

namespace blink {

namespace {
bool (*g_may_read)(v8::Local<v8::Context>) = nullptr;
}  // namespace

void SetFirefoxCanvasReader(bool (*may_read)(v8::Local<v8::Context> context)) {
  g_may_read = may_read;
}

bool FirefoxAddOnMayReadCanvas() {
  // The extension renderer knows the main thread's contexts alone.
  if (!g_may_read || !IsMainThread()) {
    return false;
  }
  v8::Isolate* isolate = v8::Isolate::TryGetCurrent();
  if (!isolate || !isolate->InContext()) {
    return false;
  }
  v8::HandleScope scope(isolate);
  return g_may_read(isolate->GetCurrentContext());
}

std::optional<PaintRecord> PaintFirefoxWindow(LocalFrame& frame,
                                              const gfx::Rect& rect) {
  LocalFrameView* view = frame.View();
  // A ResizeObserver's callback, for one, runs during an update, and Blink
  // can't start another one then.
  if (!view || view->IsUpdatingLifecycle() ||
      !view->UpdateAllLifecyclePhasesExceptPaint(
          DocumentUpdateReason::kDragImage)) {
    return std::nullopt;
  }
  // The update can run script, which can take the frame away.
  if (!frame.View() || !frame.View()->GetLayoutView()) {
    return std::nullopt;
  }
  view = frame.View();

  base::AutoReset<bool> drawing(&g_firefox_draws_window, true);
  PaintRecordBuilder builder;
  view->PaintOutsideOfLifecycle(builder.Context(),
                                PaintFlag::kOmitCompositingInfo,
                                CullRect(rect));
  // In the page's own coordinates, so neither its scroll position nor the
  // window's edges change the picture.
  return builder.EndRecording(view->GetLayoutView()
                                  ->FirstFragment()
                                  .ContentsProperties()
                                  .Unalias());
}

}  // namespace blink
