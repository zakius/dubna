// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_FIREFOX_EARLY_RESPONSES_H_
#define EXTENSIONS_RENDERER_FIREFOX_EARLY_RESPONSES_H_

#include "extensions/common/mojom/frame.mojom.h"

namespace content {
class RenderFrame;
}  // namespace content

namespace extensions {

class ScriptContext;

// Firefox add-ons (dubna's webextensions/README.md): a background made from the
// manifest's background.scripts runs all its scripts before the first answer of
// an API. Firefox has no such rule, but its storage and other APIs take longer
// to answer than the few files take to load. Chromium often answers between two
// scripts, and code after an `await` then misses what a later script defines
// (RoQoL's `IsFeatureKilled is not defined`).
//
// The answers wait until the page's DOMContentLoaded. Nothing that comes before
// it waits for an answer: the page has only the manifest's own files, and a
// module's top-level await doesn't hold the event back. A background.page may
// have a slow remote style sheet between its scripts, so it doesn't wait.

// Watches the load of `context`'s page if it is such a background.
void WatchFirefoxBackgroundLoad(const ScriptContext& context);

// `callback`, which takes an API's answer for `frame`, or one that keeps the
// answer until the watched page has loaded.
mojom::LocalFrameHost::RequestCallback HoldEarlyFirefoxResponse(
    content::RenderFrame* frame,
    mojom::LocalFrameHost::RequestCallback callback);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_FIREFOX_EARLY_RESPONSES_H_
