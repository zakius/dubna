// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_FIREFOX_OPEN_PAGES_H_
#define EXTENSIONS_RENDERER_FIREFOX_OPEN_PAGES_H_

#include "third_party/blink/public/web/web_document.h"

class GURL;

namespace extensions {

class ScriptContext;

namespace mojom {
class HostID;
}

// Firefox add-ons (dubna's webextensions/README.md): whether `host_id` is one
// (firefox_add_on.h).
bool IsFirefoxAddOnHost(const mojom::HostID& host_id);

// The key under which the style sheet at `url` of `host_id`'s content scripts
// goes into a document, so that it can go when the add-on stops
// (firefox_open_pages.cc). Null for any other extension: Blink then makes a key
// of its own, as in Chromium.
blink::WebStyleSheetKey FirefoxContentStyleSheetKey(
    const mojom::HostID& host_id,
    const GURL& url);

// Ends everything that the content scripts of `context` do, if they are a
// Firefox add-on's: for an add-on that stops.
void EndFirefoxContentScripts(ScriptContext* context);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_FIREFOX_OPEN_PAGES_H_
