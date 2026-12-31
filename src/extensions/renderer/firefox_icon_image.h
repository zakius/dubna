// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_FIREFOX_ICON_IMAGE_H_
#define EXTENSIONS_RENDERER_FIREFOX_ICON_IMAGE_H_

#include "third_party/skia/include/core/SkBitmap.h"
#include "v8/include/v8-forward.h"

namespace gfx {
class Size;
}

namespace extensions {

class ScriptContext;

// Firefox add-ons (dubna's webextensions/README.md): the pixels of `image`, an
// <img> of the add-on's page that may show another site's image. A page can't
// read those pixels, so the add-on must never get them: a caller sends them to
// the browser, in objects that the add-on's code can't reach. An SVG without a
// size of its own is drawn at `svg_size`. Gives an empty bitmap for anything
// else, for an image without pixels, and for an extension that isn't a Firefox
// add-on.
SkBitmap FirefoxImagePixels(const ScriptContext& script_context,
                            v8::Local<v8::Object> image,
                            const gfx::Size& svg_size);

// Firefox add-ons (dubna's webextensions/README.md): setIcon() takes the
// address of another site's image too, which a page may show but not read. So
// for a Firefox add-on, firefox_svg_icons.js hands on the loaded <img> itself,
// and the browser gets its pixels from here, never the add-on: only
// getSetIconHandler() in set_icon.js may get them, which sends them on. Two
// more callers of SetIconCommon() would give them to the extension, and a
// Firefox add-on must not have either: declarativeContent.SetIcon
// (firefox_optional_permission.h) and omnibox.sendSuggestions()
// (firefox_members.cc).
//
// If `image` is such an <img>, sets `bitmap_value` to it, drawn in a square of
// `size` px (at most the largest icon that the browser takes) with its aspect
// ratio kept, as SetIconNatives gives an ImageData to the browser. Returns
// false for anything else, for an image without pixels, and for an extension
// that isn't a Firefox add-on.
bool FirefoxIconImage(const ScriptContext& script_context,
                      v8::Local<v8::Object> image,
                      int size,
                      v8::Local<v8::Value>* bitmap_value);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_FIREFOX_ICON_IMAGE_H_
