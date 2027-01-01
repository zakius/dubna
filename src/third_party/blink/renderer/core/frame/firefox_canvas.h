// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_FIREFOX_CANVAS_H_
#define THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_FIREFOX_CANVAS_H_

#include <optional>

#include "third_party/blink/renderer/core/core_export.h"
#include "third_party/blink/renderer/platform/graphics/paint/paint_record.h"

namespace gfx {
class Rect;
}

namespace blink {
class LocalFrame;

// Whether the calling script is a Firefox add-on's that may read a tainted
// canvas (public/web/web_firefox_canvas.h).
CORE_EXPORT bool FirefoxAddOnMayReadCanvas();

// Paints `rect` of the page in `frame`, in layout pixels from the page's top
// left corner, for drawWindow()
// (public/web/modules/canvas/web_firefox_draw_window.h). Nothing when the page
// can't be painted now: it has no layout, or its layout is being updated.
CORE_EXPORT std::optional<PaintRecord> PaintFirefoxWindow(
    LocalFrame& frame,
    const gfx::Rect& rect);

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_FIREFOX_CANVAS_H_
