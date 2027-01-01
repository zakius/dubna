// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "third_party/blink/public/web/modules/canvas/web_firefox_draw_window.h"

#include <array>
#include <cmath>
#include <optional>

#include "third_party/blink/renderer/bindings/core/v8/binding_security.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_binding_for_core.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_window.h"
#include "third_party/blink/renderer/bindings/modules/v8/v8_canvas_rendering_context_2d.h"
#include "third_party/blink/renderer/core/css/parser/css_parser.h"
#include "third_party/blink/renderer/core/frame/firefox_canvas.h"
#include "third_party/blink/renderer/core/frame/local_dom_window.h"
#include "third_party/blink/renderer/core/frame/local_frame.h"
#include "third_party/blink/renderer/core/frame/local_frame_view.h"
#include "third_party/blink/renderer/core/paint/paint_layer_scrollable_area.h"
#include "third_party/blink/renderer/modules/canvas/canvas2d/base_rendering_context_2d.h"
#include "third_party/blink/renderer/modules/canvas/canvas2d/canvas_rendering_context_2d.h"
#include "third_party/blink/renderer/platform/bindings/v8_throw_exception.h"
#include "third_party/blink/renderer/platform/graphics/color.h"
#include "third_party/blink/renderer/platform/wtf/casting.h"
#include "ui/gfx/geometry/rect_conversions.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/skia_conversions.h"
#include "v8/include/v8-function-callback.h"
#include "v8/include/v8-primitive.h"

namespace blink {

namespace {
// Firefox's limit for a side of the picture.
constexpr double kMaxSide = 0xffff;
}  // namespace

void BaseRenderingContext2D::DrawFirefoxWindow(const PaintRecord& record,
                                               const gfx::RectF& source,
                                               float zoom,
                                               const Color& background) {
  SetOriginTaintedByContent();
  const SkRect destination =
      SkRect::MakeWH(source.width() / zoom, source.height() / zoom);
  Draw<OverdrawOp::kNone>(
      [&](MemoryManagedPaintCanvas* canvas, const cc::PaintFlags* flags) {
        cc::RecordPaintCanvas::DisableFlushCheckScope disable_flush_check(
            static_cast<cc::RecordPaintCanvas*>(canvas));
        const int saved = canvas->getSaveCount();
        // The background and the page are one picture to the canvas's
        // globalAlpha, globalCompositeOperation and filter.
        cc::PaintFlags layer;
        layer.setBlendMode(flags->getBlendMode());
        layer.setImageFilter(flags->getImageFilter());
        layer.setColor(flags->getColor4f());
        canvas->saveLayer(destination, layer);
        canvas->clipRect(destination);
        cc::PaintFlags fill;
        fill.setColor(background.toSkColor4f());
        canvas->drawRect(destination, fill);
        canvas->scale(1 / zoom, 1 / zoom);
        canvas->translate(-source.x(), -source.y());
        canvas->drawPicture(record);
        canvas->restoreToCount(saved);
      },
      [](const SkIRect&) { return false; }, gfx::SkRectToRectF(destination),
      CanvasRenderingContext2DState::kImagePaintType,
      CanvasRenderingContext2DState::kNonOpaqueImage,
      CanvasPerformanceMonitor::DrawType::kElement, /*resolve_filter=*/true);
  // Draw() resolves the canvas's filter first, which can run script that resets
  // the canvas and with it the taint. No script runs between that and here.
  SetOriginTaintedByContent();
}

void FirefoxDrawWindow(const v8::FunctionCallbackInfo<v8::Value>& info) {
  v8::Isolate* isolate = info.GetIsolate();
  CanvasRenderingContext2D* canvas =
      V8CanvasRenderingContext2D::ToWrappable(isolate, info.This());
  if (!canvas) {
    V8ThrowException::ThrowTypeError(isolate, "Illegal invocation");
    return;
  }
  if (info.Length() < 6) {
    V8ThrowException::ThrowTypeError(
        isolate,
        "CanvasRenderingContext2D.drawWindow: At least 6 arguments required");
    return;
  }

  // The arguments first: converting one can run script.
  v8::Local<v8::Context> context = isolate->GetCurrentContext();
  std::array<double, 4> numbers;
  for (size_t i = 0; i < numbers.size(); ++i) {
    if (!info[static_cast<int>(i) + 1]->NumberValue(context).To(&numbers[i])) {
      return;
    }
    if (!std::isfinite(numbers[i])) {
      V8ThrowException::ThrowTypeError(
          isolate,
          "CanvasRenderingContext2D.drawWindow: Argument is not a finite "
          "floating-point value");
      return;
    }
  }
  const auto [x, y, width, height] = numbers;
  v8::Local<v8::String> color_text;
  uint32_t flags = 0;
  if (!info[5]->ToString(context).ToLocal(&color_text) ||
      !info[6]->Uint32Value(context).To(&flags)) {
    return;
  }

  auto* window =
      DynamicTo<LocalDOMWindow>(V8Window::ToWrappable(isolate, info[0]));
  if (!window || !window->GetFrame() ||
      !BindingSecurity::ShouldAllowAccessTo(CurrentDOMWindow(isolate),
                                            static_cast<DOMWindow*>(window))) {
    V8ThrowException::ThrowTypeError(
        isolate,
        "CanvasRenderingContext2D.drawWindow: Argument 1 is not a Window that "
        "this script can access");
    return;
  }
  if (std::abs(width) < 1 || std::abs(height) < 1) {
    return;
  }
  Color background;
  if (width < 0 || height < 0 || width > kMaxSide || height > kMaxSide ||
      !CSSParser::ParseColor(background, ToCoreString(isolate, color_text))) {
    V8ThrowException::ThrowError(
        isolate, "CanvasRenderingContext2D.drawWindow: Invalid size or colour");
    return;
  }

  // Layout counts in the screen's pixels, with the page's zoom.
  LocalFrame& frame = *window->GetFrame();
  const float zoom = frame.LayoutZoomFactor();
  gfx::RectF source(x, y, width, height);
  source.Scale(zoom);
  if ((flags & kFirefoxDrawWindowView) && frame.View()) {
    source.Offset(frame.View()->LayoutViewport()->GetScrollOffset());
  }
  std::optional<PaintRecord> record =
      PaintFirefoxWindow(frame, gfx::ToEnclosingRect(source));
  if (!record) {
    V8ThrowException::ThrowError(
        isolate,
        "CanvasRenderingContext2D.drawWindow: The window can't be drawn now");
    return;
  }
  canvas->DrawFirefoxWindow(*record, source, zoom, background);
}

}  // namespace blink
