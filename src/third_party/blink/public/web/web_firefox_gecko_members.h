// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef THIRD_PARTY_BLINK_PUBLIC_WEB_WEB_FIREFOX_GECKO_MEMBERS_H_
#define THIRD_PARTY_BLINK_PUBLIC_WEB_WEB_FIREFOX_GECKO_MEMBERS_H_

#include <optional>

#include "third_party/blink/public/platform/web_common.h"
#include "ui/gfx/geometry/point_f.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace blink {

// Firefox add-ons (dubna): what extensions/renderer/firefox_gecko_members.cc
// needs from the DOM.

// How far `element` can scroll, in CSS pixels: the highest scrollLeft and
// scrollTop. Nothing if it is no element.
BLINK_EXPORT std::optional<gfx::PointF> FirefoxScrollMax(
    v8::Local<v8::Value> element);

// The same for the window of `context`.
BLINK_EXPORT gfx::PointF FirefoxWindowScrollMax(
    v8::Local<v8::Context> context);

// Where on the screen the page's area of the window of `context` begins.
BLINK_EXPORT gfx::PointF FirefoxInnerScreen(v8::Local<v8::Context> context);

// The node that `event` was sent to, also when it is in a shadow tree that
// `event.target` hides. Null for an event that was never sent. Empty if `event`
// is no event.
BLINK_EXPORT v8::Local<v8::Value> FirefoxOriginalTarget(
    v8::Local<v8::Context> context,
    v8::Local<v8::Value> event);

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_PUBLIC_WEB_WEB_FIREFOX_GECKO_MEMBERS_H_
