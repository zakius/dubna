// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_FIREFOX_ICON_IMAGE_H_
#define EXTENSIONS_RENDERER_FIREFOX_ICON_IMAGE_H_

#include "v8/include/v8-forward.h"

namespace extensions {

class ScriptContext;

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
