// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/renderer/extensions/api/firefox_notification_images.h"

#include <algorithm>
#include <optional>
#include <string>

#include "base/check.h"
#include "chrome/common/extensions/api/notifications/notification_style.h"
#include "extensions/renderer/firefox_icon_image.h"
#include "extensions/renderer/script_context.h"
#include "gin/converter.h"
#include "third_party/blink/public/web/web_array_buffer.h"
#include "third_party/blink/public/web/web_array_buffer_converter.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "third_party/skia/include/core/SkImageInfo.h"
#include "third_party/skia/include/core/SkSamplingOptions.h"
#include "ui/base/resource/resource_scale_factor.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/geometry/size_conversions.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-function-callback.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"

namespace extensions {

namespace {

v8::Local<v8::Object> ObjectWithoutPrototype(v8::Isolate* isolate) {
  return v8::Object::New(isolate, v8::Null(isolate), nullptr, nullptr, 0);
}

// `pixels`, no larger than `max_size` and with its aspect ratio kept, as the
// NotificationBitmap of the notifications API: unpremultiplied RGBA. Empty when
// there isn't enough memory.
v8::Local<v8::Object> NotificationBitmap(v8::Local<v8::Context> context,
                                         const SkBitmap& pixels,
                                         const gfx::Size& max_size) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  const float scale =
      std::min({1.f, static_cast<float>(max_size.width()) / pixels.width(),
                static_cast<float>(max_size.height()) / pixels.height()});
  const int width = std::max(1, static_cast<int>(pixels.width() * scale));
  const int height = std::max(1, static_cast<int>(pixels.height() * scale));
  const SkImageInfo info = SkImageInfo::Make(
      width, height, kRGBA_8888_SkColorType, kPremul_SkAlphaType);
  SkBitmap drawn;
  if (!drawn.tryAllocPixels(info) ||
      !pixels.pixmap().scalePixels(
          drawn.pixmap(),
          SkSamplingOptions(SkFilterMode::kLinear, SkMipmapMode::kLinear))) {
    return v8::Local<v8::Object>();
  }
  blink::WebArrayBuffer buffer =
      blink::WebArrayBuffer::Create(info.computeMinByteSize(), 1);
  if (!drawn.readPixels(info.makeAlphaType(kUnpremul_SkAlphaType),
                        buffer.ByteSpan().data(), info.minRowBytes(), 0, 0)) {
    return v8::Local<v8::Object>();
  }

  v8::Local<v8::Object> bitmap = ObjectWithoutPrototype(isolate);
  auto set = [&](const char* key, v8::Local<v8::Value> value) {
    CHECK(bitmap
              ->CreateDataProperty(context, gin::StringToSymbol(isolate, key),
                                   value)
              .FromJust());
  };
  set("width", v8::Integer::New(isolate, width));
  set("height", v8::Integer::New(isolate, height));
  set("data", blink::WebArrayBufferConverter::ToV8Value(&buffer, isolate));
  return bitmap;
}

}  // namespace

void DrawFirefoxNotificationImages(
    ScriptContext* script_context,
    const v8::FunctionCallbackInfo<v8::Value>& args) {
  CHECK_EQ(1, args.Length());
  CHECK(args[0]->IsObject());
  v8::Isolate* isolate = args.GetIsolate();
  v8::Local<v8::Context> context = script_context->v8_context();
  v8::Local<v8::Object> options = args[0].As<v8::Object>();
  v8::Local<v8::Array> keys;
  if (!options->GetOwnPropertyNames(context).ToLocal(&keys)) {
    return;
  }

  const NotificationBitmapSizes sizes = GetNotificationBitmapSizes();
  const float scale_factor = ui::GetScaleForMaxSupportedResourceScaleFactor();
  auto max_size = [&](std::string_view key) -> std::optional<gfx::Size> {
    if (key == "iconBitmap") {
      return gfx::ScaleToFlooredSize(sizes.icon_size, scale_factor);
    }
    if (key == "appIconMaskBitmap") {
      return gfx::ScaleToFlooredSize(sizes.app_icon_mask_size, scale_factor);
    }
    if (key == "imageBitmap") {
      return gfx::ScaleToFlooredSize(sizes.image_size, scale_factor);
    }
    return std::nullopt;
  };

  v8::Local<v8::Object> copy = ObjectWithoutPrototype(isolate);
  for (uint32_t i = 0; i < keys->Length(); ++i) {
    v8::Local<v8::Value> key;
    v8::Local<v8::Value> value;
    if (!keys->Get(context, i).ToLocal(&key) || !key->IsName() ||
        !options->Get(context, key).ToLocal(&value)) {
      return;
    }
    const std::optional<gfx::Size> image_size =
        max_size(gin::V8ToString(isolate, key));
    v8::Local<v8::Value> data;
    if (image_size && value->IsObject() &&
        value.As<v8::Object>()
            ->Get(context, gin::StringToSymbol(isolate, "data"))
            .ToLocal(&data) &&
        data->IsObject() && !data->IsArrayBuffer()) {
      const SkBitmap pixels = FirefoxImagePixels(
          *script_context, data.As<v8::Object>(), *image_size);
      v8::Local<v8::Object> bitmap;
      if (!pixels.drawsNothing()) {
        bitmap = NotificationBitmap(context, pixels, *image_size);
      }
      if (bitmap.IsEmpty()) {
        // As in Firefox, the notification shows without the image.
        continue;
      }
      value = bitmap;
    }
    if (!copy->CreateDataProperty(context, key.As<v8::Name>(), value)
             .FromMaybe(false)) {
      return;
    }
  }
  args.GetReturnValue().Set(copy);
}

}  // namespace extensions
