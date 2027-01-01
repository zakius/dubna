// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_FIREFOX_PAGE_OBJECTS_H_
#define THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_FIREFOX_PAGE_OBJECTS_H_

namespace blink {

class Event;

// Firefox add-ons (dubna): whether a page may have every object that `event`
// leads to. An object such as a content script's own XMLHttpRequest or
// MessagePort isn't the page's.
bool LeadsToFirefoxPageObjectsOnly(Event& event);

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_FIREFOX_PAGE_OBJECTS_H_
