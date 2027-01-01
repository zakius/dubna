// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef THIRD_PARTY_BLINK_RENDERER_CORE_STYLE_FIREFOX_DRAWS_WINDOW_H_
#define THIRD_PARTY_BLINK_RENDERER_CORE_STYLE_FIREFOX_DRAWS_WINDOW_H_

namespace blink {

// True while drawWindow() paints a page for a Firefox add-on
// (firefox_canvas.h). Visited links are then painted as unvisited, since the
// add-on reads the picture and could tell from it where the user has been. And
// the painted part of the page may be outside its window, where Blink
// otherwise paints nothing. The page's own scrollbars and overlay scrollbars
// are left out, as in Firefox's pictures. Main thread only, as painting is.
inline bool g_firefox_draws_window = false;

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_CORE_STYLE_FIREFOX_DRAWS_WINDOW_H_
