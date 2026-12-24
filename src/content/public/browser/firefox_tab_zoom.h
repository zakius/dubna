// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CONTENT_PUBLIC_BROWSER_FIREFOX_TAB_ZOOM_H_
#define CONTENT_PUBLIC_BROWSER_FIREFOX_TAB_ZOOM_H_

#include "base/functional/callback_forward.h"
#include "content/common/content_export.h"

namespace content {

class WebContents;

// Firefox add-ons (dubna's webextensions/README.md): runs `callback` once the
// page of `contents` has the zoom that the browser has set for it, so that a
// script that runs after tabs.setZoom() finds it. The zoom goes to the page's
// widget and scripts go to its frame, each in its own order. `callback` also
// runs, maybe at once, when there is no page to wait for.
CONTENT_EXPORT void RunWhenFirefoxZoomArrived(WebContents& contents,
                                              base::OnceClosure callback);

}  // namespace content

#endif  // CONTENT_PUBLIC_BROWSER_FIREFOX_TAB_ZOOM_H_
