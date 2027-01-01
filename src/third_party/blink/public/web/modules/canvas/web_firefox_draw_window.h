// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef THIRD_PARTY_BLINK_PUBLIC_WEB_MODULES_CANVAS_WEB_FIREFOX_DRAW_WINDOW_H_
#define THIRD_PARTY_BLINK_PUBLIC_WEB_MODULES_CANVAS_WEB_FIREFOX_DRAW_WINDOW_H_

#include <cstdint>

#include "third_party/blink/public/platform/web_common.h"
#include "v8/include/v8-forward.h"

namespace blink {

// The one flag of drawWindow() that changes the picture here: x and y count from
// what the window shows, not from the top of its page.
inline constexpr uint32_t kFirefoxDrawWindowView = 0x04;

// Firefox add-ons (dubna's webextensions/README.md): Gecko's
// CanvasRenderingContext2D.drawWindow(window, x, y, w, h, bgColor, flags), for
// the scripts that extensions/renderer/firefox_draw_window.h gives it to.
//
// It paints the part of the page into the canvas before it returns, beyond what
// the window shows too. Only a window that the script can access is painted, and
// of its frames only those in this process: the others stay blank, as in
// Firefox. Visited links look like the others. The canvas is tainted, so the
// page can't read what an add-on drew on it (web_firefox_canvas.h).
BLINK_MODULES_EXPORT void FirefoxDrawWindow(
    const v8::FunctionCallbackInfo<v8::Value>& info);

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_PUBLIC_WEB_MODULES_CANVAS_WEB_FIREFOX_DRAW_WINDOW_H_
