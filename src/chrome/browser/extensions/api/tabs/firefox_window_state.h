// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_WINDOW_STATE_H_
#define CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_WINDOW_STATE_H_

#include "base/functional/callback_forward.h"
#include "base/memory/weak_ptr.h"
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
// Whether the response of `function`, which made `window`, has to wait for
// `state`: only that of a Firefox add-on, and not once the window has it.
bool WaitsForFirefoxWindowState(const ExtensionFunction& function,
                                api::windows::WindowState state,
                                const BrowserWindowInterface& window);

// Runs `respond` once `window` is in `state`, or is gone, or after a second: a
// window system may refuse a state. Until then a window that has to be
// minimized is asked again.
void WaitForFirefoxWindowState(base::WeakPtr<BrowserWindowInterface> window,
                               api::windows::WindowState state,
                               base::OnceClosure respond);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_WINDOW_STATE_H_
