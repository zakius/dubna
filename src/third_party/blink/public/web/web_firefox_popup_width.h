// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef THIRD_PARTY_BLINK_PUBLIC_WEB_WEB_FIREFOX_POPUP_WIDTH_H_
#define THIRD_PARTY_BLINK_PUBLIC_WEB_WEB_FIREFOX_POPUP_WIDTH_H_

#include "third_party/blink/public/platform/web_common.h"

namespace blink {

class WebLocalFrame;

// Firefox add-ons (dubna's webextensions/README.md): the document in `frame`,
// the top document of a Firefox add-on's popup, gets the width Firefox gives
// such a popup when it sizes the popup to its content
// (renderer/core/frame/firefox_popup_width.h).
BLINK_EXPORT void UseFirefoxPopupWidth(WebLocalFrame* frame);

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_PUBLIC_WEB_WEB_FIREFOX_POPUP_WIDTH_H_
