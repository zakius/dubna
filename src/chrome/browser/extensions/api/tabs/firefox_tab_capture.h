// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_TAB_CAPTURE_H_
#define CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_TAB_CAPTURE_H_

#include <optional>
#include <string>

#include "base/functional/callback_forward.h"
#include "base/types/expected.h"
#include "extensions/common/api/extension_types.h"

namespace content {
class WebContents;
}  // namespace content

namespace extensions {

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): Firefox's tabs.captureTab
// and tabs.captureVisibleTab. Firefox draws the page anew for a capture, so it
// can also capture a background tab, a part of the page that is scrolled out of
// view, and at a scale larger than the screen's.
//
// A page that the add-on may not read, such as the browser's own pages, another
// extension's or a site that a policy keeps from it, gives a small blurred
// image, as in Firefox: enough for a thumbnail, too little to read. A `rect` of
// such a page gives a single blank pixel.

// What a tab must be for a capture, in Firefox's words.
inline constexpr char kFirefoxInvisibleTabError[] =
    "Cannot capture invisible tab";

// A data: URL of the image, or an error.
using FirefoxTabCapture = base::expected<std::string, std::string>;

// Whether `extension`, a Firefox add-on, may capture the tab of `contents`. It
// needs access to all sites or, if `active_tab_suffices`, activeTab's access to
// this tab. If it may not, sets `error`.
bool CanFirefoxAddOnCapture(const Extension& extension,
                            content::WebContents& contents,
                            bool active_tab_suffices,
                            std::string* error);

// Captures the page of `contents` for `extension` as `details` says, with
// Firefox's defaults, once a new tab has its first page. Call
// CanFirefoxAddOnCapture() first. `callback` may run before this returns.
void CaptureFirefoxTab(
    const Extension& extension,
    content::WebContents& contents,
    std::optional<api::extension_types::ImageDetails> details,
    base::OnceCallback<void(FirefoxTabCapture)> callback);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_TAB_CAPTURE_H_
