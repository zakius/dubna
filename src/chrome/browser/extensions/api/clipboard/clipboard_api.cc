// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/clipboard/clipboard_api.h"

#include "build/build_config.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"

#if !BUILDFLAG(IS_ANDROID)
#include <algorithm>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "base/containers/span.h"
#include "base/functional/bind.h"
#include "base/strings/strcat.h"
#include "chrome/browser/enterprise/data_protection/data_protection_clipboard_utils.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/clipboard_types.h"
#include "extensions/common/api/clipboard.h"
#include "services/data_decoder/public/cpp/decode_image.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "ui/base/clipboard/clipboard_buffer.h"
#include "ui/base/clipboard/clipboard_format_type.h"
#include "ui/base/clipboard/clipboard_metadata.h"
#include "ui/base/clipboard/scoped_clipboard_writer.h"
#include "ui/base/data_transfer_policy/data_transfer_endpoint.h"
#include "ui/gfx/geometry/size.h"
#include "url/gurl.h"
#endif

namespace extensions {

ExtensionFunction::ResponseAction ClipboardSetImageDataFunction::Run() {
  if (!IsFirefoxAddOn(*extension())) {
    // ExtensionFunctionDispatcher's error for a function that isn't
    // implemented, as this one isn't in Chromium.
    return RespondNow(Error("Access to extension API denied."));
  }
  return SetImageData();
}

#if BUILDFLAG(IS_ANDROID)

ExtensionFunction::ResponseAction
ClipboardSetImageDataFunction::SetImageData() {
  return RespondNow(
      Error("Writing images to the clipboard is not supported on Android"));
}

#else

namespace {

// The decoder takes any image, and Firefox only one of the type that the
// add-on named, so the file's first bytes must be that type's.
bool HasSignature(base::span<const uint8_t> data,
                  const std::string& image_type) {
  static constexpr uint8_t kPng[] = {0x89, 'P',  'N',  'G',
                                     '\r', '\n', 0x1a, '\n'};
  static constexpr uint8_t kJpeg[] = {0xff, 0xd8, 0xff};
  const base::span<const uint8_t> signature =
      image_type == "png" ? base::span<const uint8_t>(kPng)
                          : base::span<const uint8_t>(kJpeg);
  return data.size() >= signature.size() &&
         std::ranges::equal(data.first(signature.size()), signature);
}

std::string InvalidImageError(const std::string& image_type) {
  return base::StrCat({"Data is not a valid ", image_type, " image"});
}

// Copies what the policies let through.
void WriteToClipboard(const GURL& source,
                      bool off_the_record,
                      const content::ClipboardPasteData& data,
                      const std::optional<std::u16string>& replacement) {
  if (!replacement && data.bitmap.drawsNothing()) {
    return;
  }
  ui::ScopedClipboardWriter writer(ui::ClipboardBuffer::kCopyPaste);
  writer.SetDataSourceURL(source, source);
  if (off_the_record) {
    writer.MarkAsOffTheRecord();
  }
  if (replacement) {
    writer.WriteText(*replacement);
  } else {
    writer.WriteImage(data.bitmap);
  }
}

}  // namespace

ExtensionFunction::ResponseAction
ClipboardSetImageDataFunction::SetImageData() {
  std::optional<api::clipboard::SetImageData::Params> params =
      api::clipboard::SetImageData::Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);
  const std::vector<uint8_t>& image_data = params->image_data;
  const std::string image_type = api::clipboard::ToString(params->type);
  if (!HasSignature(image_data, image_type)) {
    return RespondNow(Error(InvalidImageError(image_type)));
  }
  // An image over the limit is made smaller, as in Chromium's own
  // clipboard.setImageData() on ChromeOS.
  data_decoder::DecodeImageIsolated(
      image_data, data_decoder::mojom::ImageCodec::kDefault,
      /*shrink_to_fit=*/true, data_decoder::kDefaultMaxSizeInBytes, gfx::Size(),
      base::BindOnce(&ClipboardSetImageDataFunction::OnDecoded, this,
                     image_type));
  return RespondLater();
}

void ClipboardSetImageDataFunction::OnDecoded(const std::string& image_type,
                                              const SkBitmap& bitmap) {
  if (!browser_context()) {
    // The browser is closing.
    return;
  }
  if (bitmap.drawsNothing()) {
    Respond(Error(InvalidImageError(image_type)));
    return;
  }
  const GURL source = extension()->url();
  const bool off_the_record = browser_context()->IsOffTheRecord();
  content::ClipboardPasteData data;
  data.bitmap = bitmap;
  // The policies for copies from a page (ClipboardHostImpl::WriteImage())
  // apply here too. A background page has no tab for their dialogs, and a popup
  // may be gone by now, so the source is one without a tab, as a service
  // worker's.
  enterprise_data_protection::IsClipboardCopyAllowedByPolicy(
      content::ClipboardEndpoint::ForServiceWorker(
          ui::DataTransferEndpoint(source, {.notify_if_restricted = false,
                                            .off_the_record = off_the_record}),
          base::BindRepeating(&ClipboardSetImageDataFunction::browser_context,
                              this)),
      {
          .size = data.size(),
          .format_type = ui::ClipboardFormatType::BitmapType(),
      },
      data,
      base::BindOnce(
          [](scoped_refptr<ClipboardSetImageDataFunction> function,
             const GURL& source, bool off_the_record,
             const ui::ClipboardFormatType& format,
             const content::ClipboardPasteData& data,
             std::optional<std::u16string> replacement) {
            WriteToClipboard(source, off_the_record, data, replacement);
            function->Respond(function->NoArguments());
          },
          base::WrapRefCounted(this), source, off_the_record));
}

#endif  // BUILDFLAG(IS_ANDROID)

}  // namespace extensions
