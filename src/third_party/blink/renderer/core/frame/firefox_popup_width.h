// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_FIREFOX_POPUP_WIDTH_H_
#define THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_FIREFOX_POPUP_WIDTH_H_

#include "third_party/blink/renderer/core/scroll/scroll_types.h"
#include "ui/gfx/geometry/size.h"

namespace blink {

class Document;
class LayoutView;
class LocalFrameView;

// Firefox add-ons (dubna's webextensions/README.md): Firefox sizes an add-on's
// popup to its content within 800 by 600 pixels, as Chromium does, but it
// lays the content out as wide as it can first (getContentSize()): the popup
// is as wide as its content's max-content width, or 800 pixels if that is
// wider. So a popup of wrapping text is 800 pixels wide, and four boxes in a
// row stay in a row. Chromium's autosize starts from the popup's minimum width
// instead (frame_view_auto_size_info.cc), so the text wraps at its longest
// word and the boxes stack, which also makes the popup taller.
//
// The content's height is measured at that width and at the popup's minimum
// height, so that a page in quirks mode, whose root fills the popup's height,
// can get shorter too.
//
// When the content is taller than the popup, Firefox's vertical scroll bar
// takes its room from the content's width, and the popup keeps its width.
// Here too, unless the content can't get that much narrower: then the popup
// widens for the scroll bar, as Chromium's does, so nothing is cut off.
//
// Content that overflows the page sideways, such as a long line in a body of a
// fixed width, doesn't widen the popup, as in Firefox: it gets a horizontal
// scroll bar, where Chromium's popup is as wide as the overflow.
//
// The document of a Firefox add-on's popup gets this width from
// UseFirefoxPopupWidth() (web_firefox_popup_width.h), which
// extensions/renderer/firefox_popup_width.cc calls. Other autosized frames
// keep Chromium's sizing, and so do vertical writing modes.

// Whether `document` has Firefox's popup width.
bool UsesFirefoxPopupWidth(Document& document);

// Keeps the widths of the content of `layout_view`, if its document has
// Firefox's popup width, for the two functions below. LayoutView::LayoutRoot()
// calls it, since the widths can be measured only during a layout.
void RecordFirefoxPopupWidths(LayoutView& layout_view);

// Starts a measure of the content of the popup in `frame_view`: turns its
// scroll bars off, and returns the size at which to lay it out for the
// measure, Firefox's width at the minimum height, within `min_size` and
// `max_size`.
gfx::Size StartFirefoxPopupMeasure(LocalFrameView& frame_view,
                                   const gfx::Size& min_size,
                                   const gfx::Size& max_size);

// The width of the popup in `frame_view`, whose content is `content_height`
// pixels tall, within `max_size`. It can be wider than `max_size` when the
// content's min-content width is; the popup then scrolls sideways.
int FirefoxPopupWidth(LocalFrameView& frame_view,
                      const gfx::Size& max_size,
                      int content_height);

// The room that a scroll bar of the popup in `frame_view` takes: none for an
// overlay one.
int FirefoxPopupScrollbarThickness(LocalFrameView& frame_view,
                                   ScrollbarOrientation orientation);

// Whether the popup in `frame_view`, `width` pixels wide, needs a horizontal
// scroll bar, which adds to its height: its content overflows it, and the page
// doesn't hide that. Not for a popup wider than `max_size`, which gets one from
// the autosize.
bool FirefoxPopupNeedsHorizontalScrollbar(LocalFrameView& frame_view,
                                          const gfx::Size& max_size,
                                          int width);

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_FIREFOX_POPUP_WIDTH_H_
