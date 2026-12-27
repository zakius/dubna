// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_PAGE_LANGUAGE_H_
#define CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_PAGE_LANGUAGE_H_

#include <optional>
#include <string>

#include "base/functional/callback_forward.h"

namespace content {
class WebContents;
}

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): tabs.detectLanguage() as
// in Firefox, which waits for the page of a new tab and reads the language in
// the page's text. Chromium answers from the model that it downloads for
// translation. This browser never has that model, so Chromium's answer here is
// only what the page says of itself.
//
// `callback` gets "und" for a page whose language nobody can tell, and nullopt
// for the browser's own pages. It may run before this returns.
void DetectFirefoxPageLanguage(
    content::WebContents& contents,
    base::OnceCallback<void(std::optional<std::string>)> callback);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_PAGE_LANGUAGE_H_
