// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/firefox_icon_image.h"

#include <stdint.h>

#include <algorithm>
#include <vector>

#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/renderer/script_context.h"
#include "skia/public/mojom/bitmap.mojom.h"
#include "third_party/blink/public/platform/web_data.h"
#include "third_party/blink/public/platform/web_string.h"
#include "third_party/blink/public/web/web_array_buffer.h"
#include "third_party/blink/public/web/web_array_buffer_converter.h"
#include "third_party/blink/public/web/web_element.h"
#include "third_party/blink/public/web/web_image.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "third_party/skia/include/core/SkCanvas.h"
#include "third_party/skia/include/core/SkImage.h"
#include "third_party/skia/include/core/SkRect.h"
#include "third_party/skia/include/core/SkSamplingOptions.h"
#include "ui/gfx/geometry/size.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"

namespace extensions {

namespace {

// The browser skips a wider icon (kActionIconMaxSize in icon_util.cc).
constexpr int kMaxSize = 160;

}  // namespace

SkBitmap FirefoxImagePixels(const ScriptContext& script_context,
                            v8::Local<v8::Object> image,
                            const gfx::Size& svg_size) {
  const Extension* extension = script_context.extension();
  // A worker has no <img>.
  if (!extension || !IsFirefoxAddOn(*extension) ||
      !script_context.web_frame()) {
    return SkBitmap();
  }
  blink::WebElement element =
      blink::WebElement::FromV8Value(script_context.isolate(), image);
  if (element.IsNull() || !element.HasHTMLTagName("img")) {
    return SkBitmap();
  }
  SkBitmap pixels = element.ImageContents();
  if (pixels.drawsNothing() && element.ImageMimeType() == "image/svg+xml") {
    // An SVG with only a viewBox has no size of its own.
    pixels = blink::WebImage::DecodeSVG(
        blink::WebData(element.CopyOfImageData()), svg_size);
  }
  return pixels;
}

bool FirefoxIconImage(const ScriptContext& script_context,
                      v8::Local<v8::Object> image,
                      int size,
                      v8::Local<v8::Value>* bitmap_value) {
  if (size <= 0) {
    return false;
  }
  size = std::min(size, kMaxSize);
  const SkBitmap whole =
      FirefoxImagePixels(script_context, image, gfx::Size(size, size));
  SkBitmap icon;
  if (whole.drawsNothing() || !icon.tryAllocN32Pixels(size, size)) {
    return false;
  }
  icon.eraseColor(SK_ColorTRANSPARENT);

  const float scale =
      static_cast<float>(size) / std::max(whole.width(), whole.height());
  const float width = whole.width() * scale;
  const float height = whole.height() * scale;
  SkCanvas canvas(icon);
  canvas.drawImageRect(
      whole.asImage(),
      SkRect::MakeXYWH((size - width) / 2, (size - height) / 2, width, height),
      SkSamplingOptions(SkFilterMode::kLinear, SkMipmapMode::kLinear));

  const std::vector<uint8_t> bytes =
      skia::mojom::InlineBitmap::Serialize(&icon);
  blink::WebArrayBuffer buffer = blink::WebArrayBuffer::Create(bytes.size(), 1);
  buffer.ByteSpan().copy_from(bytes);
  *bitmap_value = blink::WebArrayBufferConverter::ToV8Value(
      &buffer, script_context.isolate());
  return true;
}

}  // namespace extensions
