// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_FIREFOX_TOP_LEVEL_ABOUT_BLANK_H_
#define EXTENSIONS_RENDERER_FIREFOX_TOP_LEVEL_ABOUT_BLANK_H_

#include "extensions/common/extension_id.h"
#include "extensions/common/mojom/match_origin_as_fallback.mojom-shared.h"
#include "extensions/common/mojom/run_location.mojom-shared.h"

namespace blink {
class WebLocalFrame;
}

namespace extensions {

class UserScript;

// Firefox add-ons (dubna's webextensions/README.md): Firefox runs
// tabs.executeScript() with matchAboutBlank, and scripting.executeScript(),
// in a tab's top-level about:blank with an opaque origin when the add-on's
// host permissions match every http and https URL ("<all_urls>", "*://*/*"), or
// when a click gave it activeTab there:
// such a document has no origin that a pattern could match
// (MozDocumentMatcher::Matches() and DocInfo::IsTopLevelOpaqueAboutBlank() in
// Firefox's WebExtensionPolicy.cpp). Chromium's renderer refuses it, since the
// document has no creator for match_about_blank to climb to. Only a document
// without a precursor origin qualifies here: for one that a page opened (a
// sandboxed page's popup), Chromium's check decides by the opener's origin.
// Whether the Firefox add-on `extension_id` may script `frame` so, for the
// renderer's check of a programmatic injection. Other extensions keep
// Chromium's refusal. The browser's own check for scripting.executeScript() is
// extensions/browser/firefox_about_blank.h.
bool MayScriptFirefoxTopLevelAboutBlank(
    const ExtensionId& extension_id,
    blink::WebLocalFrame* frame,
    mojom::MatchOriginAsFallbackBehavior match_origin_as_fallback);

// The same for `script`, a content script that the manifest or an API
// registered. As in Firefox, it runs there when its `matches` match every http
// and https URL and it has no include_globs, whatever it excludes. Unlike
// Firefox, the add-on also needs host permissions for all of them, as Chromium
// wants for a script that an API registered.
bool MayRunFirefoxContentScriptInTopLevelAboutBlank(
    const UserScript& script,
    blink::WebLocalFrame* frame);

// When `script` runs in `frame`: at its own run_at, but in such a top-level
// about:blank a step later. Firefox gives the script a document that is done,
// with a head and a body, whatever its run_at is. At Chromium's document_start
// the head isn't there yet, and DOMContentLoaded is still to come.
mojom::RunLocation FirefoxRunLocation(const UserScript& script,
                                      blink::WebLocalFrame* frame);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_FIREFOX_TOP_LEVEL_ABOUT_BLANK_H_
