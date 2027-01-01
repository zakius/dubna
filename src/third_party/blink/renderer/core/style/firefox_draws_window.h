// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef THIRD_PARTY_BLINK_RENDERER_CORE_STYLE_FIREFOX_DRAWS_WINDOW_H_
#define THIRD_PARTY_BLINK_RENDERER_CORE_STYLE_FIREFOX_DRAWS_WINDOW_H_

namespace blink {

class LayoutView;

// What drawWindow() changes for a moment when it draws a page for a Firefox
// add-on (firefox_canvas.cc). Main thread only, as style and painting are.

// Styles take visited links as unvisited, since the add-on reads the picture
// and could tell from it where the user has been. It is the style and not the
// painting, as Blink resolves some colours before it paints, an underline's for
// one.
inline bool g_firefox_hides_visited_links = false;

// The page that is being painted. The painted part may be outside its window,
// where Blink otherwise paints nothing. Its own scrollbars and all overlay
// scrollbars are left out, as in Firefox's pictures.
inline const LayoutView* g_firefox_drawn_view = nullptr;

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_CORE_STYLE_FIREFOX_DRAWS_WINDOW_H_
