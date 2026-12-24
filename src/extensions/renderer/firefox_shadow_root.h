// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_FIREFOX_SHADOW_ROOT_H_
#define EXTENSIONS_RENDERER_FIREFOX_SHADOW_ROOT_H_

namespace extensions {

class ScriptContext;

// Gives a Firefox add-on's pages and content scripts Firefox's property
// `openOrClosedShadowRoot` of every element: its shadow root, also a closed
// one, which Chromium's chrome.dom.openOrClosedShadowRoot() gives. Null for an
// element without one, and for the browser's own, as in <video>.
void AddFirefoxShadowRoot(ScriptContext* script_context);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_FIREFOX_SHADOW_ROOT_H_
