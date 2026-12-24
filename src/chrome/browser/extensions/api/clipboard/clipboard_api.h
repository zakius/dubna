// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_CLIPBOARD_CLIPBOARD_API_H_
#define CHROME_BROWSER_EXTENSIONS_API_CLIPBOARD_CLIPBOARD_API_H_

#include <string>

#include "extensions/browser/extension_function.h"

class SkBitmap;

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): Firefox's
// clipboard.setImageData(). Not on Android, where Chromium has no clipboard
// schema, and where Firefox's function always fails.
class ClipboardSetImageDataFunction : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("clipboard.setImageData", UNKNOWN)

 protected:
  ~ClipboardSetImageDataFunction() override = default;
  ResponseAction Run() override;

 private:
  ResponseAction SetImageData();

  // `image_type` is what the add-on said the image is.
  void OnDecoded(const std::string& image_type, const SkBitmap& bitmap);
};

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_CLIPBOARD_CLIPBOARD_API_H_
