// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_FIREFOX_CANVAS_H_
#define THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_FIREFOX_CANVAS_H_

#include <cstdint>
#include <optional>

#include "third_party/blink/renderer/core/core_export.h"
#include "third_party/blink/renderer/platform/graphics/paint/paint_record.h"

namespace gfx {
class Rect;
}

namespace blink {
class CanvasRenderingContextHost;
class DOMWrapperWorld;
class ExecutionContext;
class KURL;
class LocalFrame;

// Whether the calling script is a Firefox add-on's that may read `canvas`, a
// tainted one: it may read each one (public/web/web_firefox_canvas.h), or it is
// the canvas's FirefoxReader().
CORE_EXPORT bool FirefoxAddOnMayReadCanvas(
    const CanvasRenderingContextHost* canvas);

// The world of the Firefox add-on's content script that gave an image of
// `context` the address `url` in `world`, if that is a data: URL, else 0. In
// Firefox such an image is the add-on's: a canvas that holds it is tainted for
// the page, and the add-on can read it unless something else taints it too.
int32_t FirefoxImageReader(const ExecutionContext& context,
                           const DOMWrapperWorld* world,
                           const KURL& url);

// Paints `rect` of the page in `frame`, in layout pixels from the page's top
// left corner, for drawWindow()
// (public/web/modules/canvas/web_firefox_draw_window.h). Nothing when the page
// can't be painted now: it has no layout, or its layout is being updated.
CORE_EXPORT std::optional<PaintRecord> PaintFirefoxWindow(
    LocalFrame& frame,
    const gfx::Rect& rect);

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_FIREFOX_CANVAS_H_
