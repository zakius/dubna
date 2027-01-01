// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "third_party/blink/renderer/core/frame/firefox_canvas.h"

#include "base/auto_reset.h"
#include "third_party/blink/public/web/web_firefox_canvas.h"
#include "third_party/blink/renderer/core/dom/document.h"
#include "third_party/blink/renderer/core/dom/visited_link_state.h"
#include "third_party/blink/renderer/core/frame/firefox_own_file.h"
#include "third_party/blink/renderer/core/frame/local_frame.h"
#include "third_party/blink/renderer/core/frame/local_frame_view.h"
#include "third_party/blink/renderer/core/html/canvas/canvas_rendering_context_host.h"
#include "third_party/blink/renderer/core/layout/layout_view.h"
#include "third_party/blink/renderer/core/paint/fragment_data.h"
#include "third_party/blink/renderer/core/paint/paint_flags.h"
#include "third_party/blink/renderer/core/page/frame_tree.h"
#include "third_party/blink/renderer/core/style/firefox_draws_window.h"
#include "third_party/blink/renderer/platform/bindings/dom_wrapper_world.h"
#include "third_party/blink/renderer/platform/graphics/paint/cull_rect.h"
#include "third_party/blink/renderer/platform/graphics/paint/paint_record_builder.h"
#include "third_party/blink/renderer/platform/heap/garbage_collected.h"
#include "third_party/blink/renderer/platform/weborigin/kurl.h"
#include "third_party/blink/renderer/platform/wtf/casting.h"
#include "third_party/blink/renderer/platform/wtf/wtf.h"
#include "ui/gfx/geometry/rect.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"

namespace blink {

namespace {
bool (*g_may_read)(v8::Local<v8::Context>) = nullptr;

// Restyles the links of the page under `root` as unvisited, and again as they
// are when it goes. It does so also when no link is visited: the time that
// drawWindow() takes shouldn't tell.
class HideVisitedLinks {
  STACK_ALLOCATED();

 public:
  explicit HideVisitedLinks(LocalFrame& root)
      : root_(&root), hides_(&g_firefox_hides_visited_links, true) {
    RestyleLinks(*root_);
  }
  ~HideVisitedLinks() { RestyleLinks(*root_); }

 private:
  static void RestyleLinks(LocalFrame& root) {
    for (Frame* frame = &root; frame; frame = frame->Tree().TraverseNext(&root)) {
      auto* local = DynamicTo<LocalFrame>(frame);
      if (local && local->GetDocument()) {
        local->GetDocument()->GetVisitedLinkState().InvalidateStyleForAllLinks(
            /*invalidate_visited_link_hashes=*/false);
      }
    }
  }

  LocalFrame* root_;
  base::AutoReset<bool> hides_;
};
}  // namespace

void SetFirefoxCanvasReader(bool (*may_read)(v8::Local<v8::Context> context)) {
  g_may_read = may_read;
}

bool FirefoxAddOnMayReadCanvas(const CanvasRenderingContextHost* canvas) {
  // The extension renderer knows the main thread's contexts alone.
  if (!IsMainThread()) {
    return false;
  }
  v8::Isolate* isolate = v8::Isolate::TryGetCurrent();
  if (!isolate || !isolate->InContext()) {
    return false;
  }
  v8::HandleScope scope(isolate);
  if (int32_t reader = canvas ? canvas->FirefoxReader() : 0;
      reader && DOMWrapperWorld::Current(isolate).GetWorldId() == reader) {
    return true;
  }
  return g_may_read && g_may_read(isolate->GetCurrentContext());
}

int32_t FirefoxImageReader(const ExecutionContext& context,
                           const DOMWrapperWorld* world,
                           const KURL& url) {
  return url.ProtocolIsData() && IsFirefoxContentScript(context, world)
             ? world->GetWorldId()
             : 0;
}

std::optional<PaintRecord> PaintFirefoxWindow(LocalFrame& frame,
                                              const gfx::Rect& rect) {
  LocalFrameView* view = frame.View();
  // A ResizeObserver's callback, for one, runs during an update, and Blink
  // can't start another one then.
  if (!view || view->IsUpdatingLifecycle()) {
    return std::nullopt;
  }
  // The whole local root, since that is what the update styles.
  HideVisitedLinks hide_visited_links(frame.LocalFrameRoot());
  if (!view->UpdateAllLifecyclePhasesExceptPaint(
          DocumentUpdateReason::kDragImage)) {
    return std::nullopt;
  }
  // The update can run script, which can take the frame away.
  if (!frame.View() || !frame.View()->GetLayoutView()) {
    return std::nullopt;
  }
  view = frame.View();

  PaintRecordBuilder builder;
  // Painting updates the page once more, and a script that runs then can draw
  // another window.
  const LayoutView* outer_view = g_firefox_drawn_view;
  g_firefox_drawn_view = view->GetLayoutView();
  view->PaintOutsideOfLifecycle(builder.Context(),
                                PaintFlag::kOmitCompositingInfo,
                                CullRect(rect));
  g_firefox_drawn_view = outer_view;
  if (!view->GetLayoutView()) {
    return std::nullopt;
  }
  // In the page's own coordinates, so neither its scroll position nor the
  // window's edges change the picture.
  return builder.EndRecording(view->GetLayoutView()
                                  ->FirstFragment()
                                  .ContentsProperties()
                                  .Unalias());
}

}  // namespace blink
