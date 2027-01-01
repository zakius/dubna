// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_RENDERER_EXTENSIONS_API_FIREFOX_NOTIFICATION_IMAGES_H_
#define CHROME_RENDERER_EXTENSIONS_API_FIREFOX_NOTIFICATION_IMAGES_H_

#include "v8/include/v8-forward.h"

namespace extensions {

class ScriptContext;

// Firefox add-ons (dubna's webextensions/README.md): a notification's iconUrl,
// appIconMaskUrl and imageUrl may name another site's image, which a page may
// show but not read. For those, image_util.js leaves the loaded <img> where the
// pixels belong: `data` in iconBitmap, appIconMaskBitmap and imageBitmap of the
// notification's options, `args[0]`. The bindings leave out a button's: the
// browser takes only pixels, and ends a renderer that sends anything else.
//
// Returns a copy of the options with those images drawn, at most as large as
// the browser takes them. The add-on's code may hold the original, since its
// setters on Object.prototype see it. The copy has no prototype, and only
// notifications_custom_bindings.js gets it, to send it on: the add-on must
// never get the pixels.
void DrawFirefoxNotificationImages(
    ScriptContext* script_context,
    const v8::FunctionCallbackInfo<v8::Value>& args);

}  // namespace extensions

#endif  // CHROME_RENDERER_EXTENSIONS_API_FIREFOX_NOTIFICATION_IMAGES_H_
