// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef THIRD_PARTY_BLINK_PUBLIC_WEB_WEB_FIREFOX_STYLE_H_
#define THIRD_PARTY_BLINK_PUBLIC_WEB_WEB_FIREFOX_STYLE_H_

#include "third_party/blink/public/platform/web_common.h"
#include "third_party/blink/public/platform/web_string.h"

namespace blink {

// A style sheet of a Firefox add-on with Chromium's names in the place of
// Gecko's (core/css/firefox_style.h), for what an add-on injects into a page:
// the page's own parser doesn't know whose it is.
BLINK_EXPORT WebString TranslateFirefoxStyle(const WebString& css);

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_PUBLIC_WEB_WEB_FIREFOX_STYLE_H_
