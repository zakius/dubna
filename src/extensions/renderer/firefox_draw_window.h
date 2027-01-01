// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_FIREFOX_DRAW_WINDOW_H_
#define EXTENSIONS_RENDERER_FIREFOX_DRAW_WINDOW_H_

namespace extensions {

class ScriptContext;

// Gives the context of a Firefox add-on with <all_urls>, its own page's or its
// content script's, CanvasRenderingContext2D.drawWindow()
// (third_party/blink/public/web/modules/canvas/web_firefox_draw_window.h). As in
// Firefox, such an add-on can also read a canvas that holds another site's
// image. Its user scripts get neither.
void AddFirefoxDrawWindow(ScriptContext* script_context);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_FIREFOX_DRAW_WINDOW_H_
