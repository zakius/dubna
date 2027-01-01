// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_FIREFOX_NAVIGATOR_H_
#define EXTENSIONS_RENDERER_FIREFOX_NAVIGATOR_H_

#include "v8/include/v8-forward.h"

namespace extensions {

class Extension;
class ScriptContext;

// Firefox add-ons (dubna's webextensions/README.md): many add-ons choose
// between their Firefox and Chrome code by navigator.userAgent, so a Firefox
// add-on's own pages and workers get Firefox's navigator: userAgent,
// appVersion, vendor, productSub, oscpu and buildID, and no userAgentData.
//
// Web pages, content scripts and the User-Agent header of every request, the
// add-on's too, keep Chromium's: a website sees one browser. Only what the
// add-on itself sends of its navigator names Firefox.

// Lets Blink resolve the add-on's own moz-extension: addresses in its documents.
void RegisterFirefoxAddOn(const Extension& extension);

// Gives `script_context` Firefox's navigator, if it is a Firefox add-on's page
// or background service worker, and `content`, if it is a Manifest V2 content
// script's (web_firefox_content_object.h).
void SetFirefoxNavigator(const ScriptContext& script_context);

// Does so in `context`, a new worker's on the worker's own thread, if the
// worker is a Firefox add-on's.
void SetFirefoxWorkerNavigator(v8::Local<v8::Context> context);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_FIREFOX_NAVIGATOR_H_
