// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "third_party/blink/renderer/core/frame/firefox_popup_width.h"

#include <algorithm>

#include "third_party/blink/public/mojom/scroll/scrollbar_mode.mojom-blink.h"
#include "third_party/blink/public/web/web_firefox_popup_width.h"
#include "third_party/blink/renderer/core/dom/document.h"
#include "third_party/blink/renderer/core/frame/local_frame.h"
#include "third_party/blink/renderer/core/frame/local_frame_view.h"
#include "third_party/blink/renderer/core/frame/web_local_frame_impl.h"
#include "third_party/blink/renderer/core/layout/block_node.h"
#include "third_party/blink/renderer/core/layout/constraint_space_builder.h"
#include "third_party/blink/renderer/core/layout/layout_view.h"
#include "third_party/blink/renderer/core/layout/length_utils.h"
#include "third_party/blink/renderer/core/layout/min_max_sizes.h"
#include "third_party/blink/renderer/core/paint/paint_layer_scrollable_area.h"
#include "third_party/blink/renderer/platform/heap/collection_support/heap_hash_map.h"
#include "third_party/blink/renderer/platform/heap/persistent.h"
#include "third_party/blink/renderer/platform/wtf/std_lib_extras.h"

namespace blink {

namespace {

// A page's min-content and max-content widths, rounded up.
struct ContentWidths {
  int min_width = 0;
  int max_width = 0;
};

using PopupWidths = GCedHeapHashMap<WeakMember<Document>, ContentWidths>;

// The documents of Firefox add-ons' popups, with their content's widths at
// the last layout. A document leaves the map when it is garbage collected.
PopupWidths& PopupDocuments() {
  DEFINE_STATIC_LOCAL(Persistent<PopupWidths>, documents,
                      (MakeGarbageCollected<PopupWidths>()));
  return *documents;
}

// The widths of the page in `layout_view`, as
// LayoutView::ComputeMinimumWidth() computes the first. Only during a layout:
// outside one, BlockNode::ComputeMinMaxSizes() gives a grid or a column
// flexbox, such as the body of a popup with browser_style, no width. A scroll
// bar left from the layout before doesn't count, but a page's stable
// scrollbar-gutter does, since it is always there.
ContentWidths ComputeContentWidths(LayoutView& layout_view) {
  const ComputedStyle& style = layout_view.Style();
  WritingMode mode = style.GetWritingMode();
  ConstraintSpaceBuilder builder(mode, style.GetWritingDirection(),
                                 /* is_new_fc */ true);
  MinMaxSizes sizes = BlockNode(&layout_view)
                          .ComputeMinMaxSizes(mode, SizeType::kIntrinsic,
                                              builder.ToConstraintSpace(),
                                              MinMaxSizesInput::Unconstrained())
                          .sizes;
  if (!style.IsScrollbarGutterStable()) {
    sizes -= layout_view.ComputeLogicalScrollbars().InlineSum();
  }
  return {sizes.min_size.Ceil(), sizes.max_size.Ceil()};
}

// The content's width in a popup at most `popup_width` wide, as CSS's
// shrink-to-fit width.
int ShrinkToFitWidth(const ContentWidths& widths, int popup_width) {
  return std::min(std::max(widths.min_width, popup_width), widths.max_width);
}

}  // namespace

int FirefoxPopupScrollbarThickness(LocalFrameView& frame_view,
                                   ScrollbarOrientation orientation) {
  PaintLayerScrollableArea* viewport = frame_view.LayoutViewport();
  // HypotheticalScrollbarThickness() gives an overlay scroll bar that exists
  // its thickness, though it takes no room.
  return viewport->GetLayoutBox()->UsesOverlayScrollbars()
             ? 0
             : viewport->HypotheticalScrollbarThickness(orientation);
}

void UseFirefoxPopupWidth(WebLocalFrame* frame) {
  LocalFrame* local_frame = To<WebLocalFrameImpl>(frame)->GetFrame();
  if (local_frame && local_frame->GetDocument()) {
    PopupDocuments().insert(local_frame->GetDocument(), ContentWidths());
  }
}

bool UsesFirefoxPopupWidth(Document& document) {
  LayoutView* layout_view = document.GetLayoutView();
  return layout_view && layout_view->Style().IsHorizontalWritingMode() &&
         PopupDocuments().Contains(&document);
}

void RecordFirefoxPopupWidths(LayoutView& layout_view) {
  Document& document = layout_view.GetDocument();
  if (UsesFirefoxPopupWidth(document)) {
    PopupDocuments().Set(&document, ComputeContentWidths(layout_view));
  }
}

gfx::Size StartFirefoxPopupMeasure(LocalFrameView& frame_view,
                                   const gfx::Size& min_size,
                                   const gfx::Size& max_size) {
  LayoutView& layout_view = *frame_view.GetLayoutView();
  layout_view.SetAutosizeScrollbarModes(
      mojom::blink::ScrollbarMode::kAlwaysOff,
      mojom::blink::ScrollbarMode::kAlwaysOff);
  int width =
      ShrinkToFitWidth(PopupDocuments().at(&layout_view.GetDocument()),
                       max_size.width());
  gfx::Size size(width, min_size.height());
  size.SetToMax(min_size);
  size.SetToMin(max_size);
  return size;
}

int FirefoxPopupWidth(LocalFrameView& frame_view,
                      const gfx::Size& max_size,
                      int content_height) {
  ContentWidths widths =
      PopupDocuments().at(&frame_view.GetLayoutView()->GetDocument());
  int width = ShrinkToFitWidth(widths, max_size.width());

  // The vertical scroll bar takes its room from the content, as in Firefox,
  // but the popup widens if the content can't get that narrow.
  if (content_height > max_size.height()) {
    width = std::max(width,
                     widths.min_width + FirefoxPopupScrollbarThickness(
                                            frame_view, kVerticalScrollbar));
  }
  return width;
}

bool FirefoxPopupNeedsHorizontalScrollbar(LocalFrameView& frame_view,
                                          const gfx::Size& max_size,
                                          int width) {
  const LayoutView& layout_view = *frame_view.GetLayoutView();
  const EOverflow overflow = layout_view.Style().OverflowX();
  if (width > max_size.width() || overflow == EOverflow::kHidden ||
      overflow == EOverflow::kClip) {
    return false;
  }
  PaintLayerScrollableArea* viewport = frame_view.LayoutViewport();
  if (viewport->HasVerticalScrollbar()) {
    width -= FirefoxPopupScrollbarThickness(frame_view, kVerticalScrollbar);
  }
  // The scroll width is at least the frame's own width, which can still be
  // wider than the popup's next one: then the layout at that one tells.
  const int frame_width =
      viewport->VisibleContentRect(kExcludeScrollbars).width();
  return viewport->ScrollWidth().ToInt() > std::max(width, frame_width);
}

}  // namespace blink
