// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_WINDOW_STATE_H_
#define CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_WINDOW_STATE_H_

#include "base/functional/callback_forward.h"
#include "chrome/common/extensions/api/windows.h"

class BrowserWindowInterface;
class ExtensionFunction;

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): Firefox's windows.create()
// resolves once the new window has the state it was asked for. On Linux the
// window system applies a state a moment after the window shows, so Chromium
// resolves with a window that is still "normal". On Wayland it also ignores a
// minimize until the window system has given the new window its first size
// (crbug.com/40254339), so the window stays open.
//
// If `function` is a Firefox add-on's windows.create() and `window` isn't in
// `state` yet, returns true, and calls `respond` once it is, or after a second:
// a window system may refuse a state. Until then a window that has to be
// minimized is asked again.
bool WaitForFirefoxWindowState(const ExtensionFunction& function,
                               api::windows::WindowState state,
                               BrowserWindowInterface& window,
                               base::OnceClosure respond);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_WINDOW_STATE_H_
