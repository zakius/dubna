// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef THIRD_PARTY_BLINK_RENDERER_CORE_INPUT_EXTENSION_MOUSE_DOWN_H_
#define THIRD_PARTY_BLINK_RENDERER_CORE_INPUT_EXTENSION_MOUSE_DOWN_H_

namespace blink {

class LocalFrame;
class WebMouseEvent;

// Gives extensions' content scripts a trusted mousedown of the right button
// before a touch gesture, such as a long press, opens the context menu in
// `frame`, as a right click does. A touch sends none, so an extension that
// keeps the place of the last mousedown for its menu item, as uBlock Origin
// does for "Block element", had no place or an older tap's. The page doesn't
// see this event: a press that opens the menu isn't a click for it.
//
// `menu_event` is the event the menu opens with. Content scripts can do
// anything in their listeners, also remove the frame.
void SendExtensionMouseDown(LocalFrame& frame, const WebMouseEvent& menu_event);

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_CORE_INPUT_EXTENSION_MOUSE_DOWN_H_
