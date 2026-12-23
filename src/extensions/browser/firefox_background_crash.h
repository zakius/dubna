// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_FIREFOX_BACKGROUND_CRASH_H_
#define EXTENSIONS_BROWSER_FIREFOX_BACKGROUND_CRASH_H_

namespace extensions {

class ExtensionHost;

// Firefox add-ons (dubna's webextensions/README.md): the renderer of `host`, a
// background page, popup or side panel, has gone. Chromium unloads the
// extension until the user loads it again, which empties storage.session.
// Firefox keeps the add-on, and starts its background again: a persistent page
// at once, an event page on its next event (ext-backgroundPage.js).
//
// For a Firefox add-on, this closes `host` soon, as its observers may still
// need it, and does what Firefox does with the background. Returns false for
// any other extension, and for a background that keeps crashing: Chromium's
// way then ends the loop, and offers the user to load the add-on again.
bool KeepFirefoxAddOnAfterCrash(ExtensionHost& host);

}  // namespace extensions

#endif  // EXTENSIONS_BROWSER_FIREFOX_BACKGROUND_CRASH_H_
