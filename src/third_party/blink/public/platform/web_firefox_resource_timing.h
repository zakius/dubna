// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef THIRD_PARTY_BLINK_PUBLIC_PLATFORM_WEB_FIREFOX_RESOURCE_TIMING_H_
#define THIRD_PARTY_BLINK_PUBLIC_PLATFORM_WEB_FIREFOX_RESOURCE_TIMING_H_

#include "third_party/blink/public/platform/web_common.h"
#include "third_party/blink/public/platform/web_url.h"
#include "v8/include/v8-forward.h"

namespace blink {

// Firefox add-ons (dubna's webextensions/README.md): a page's resource timing
// of another site has no details unless that site allows it. As in Firefox, an
// add-on's script gets them for a URL that it has access to. Blink asks
// `may_read` with the calling script's context, on the main thread. The
// extension renderer sets it before the first add-on's script runs, and only
// loads after that have the details.
BLINK_PLATFORM_EXPORT void SetFirefoxResourceTimingReader(
    bool (*may_read)(v8::Local<v8::Context> context, const WebURL& url));

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_PUBLIC_PLATFORM_WEB_FIREFOX_RESOURCE_TIMING_H_
