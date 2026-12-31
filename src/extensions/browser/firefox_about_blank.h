// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_FIREFOX_ABOUT_BLANK_H_
#define EXTENSIONS_BROWSER_FIREFOX_ABOUT_BLANK_H_

namespace content {
class RenderFrameHost;
}

namespace extensions {

class PermissionsData;

// Firefox add-ons (dubna's webextensions/README.md): whether the one with
// `permissions` may run scripting.executeScript() in `frame`, the top-level
// about:blank of the tab `tab_id`. The rule is the renderer's
// MayScriptFirefoxTopLevelAboutBlank()
// (extensions/renderer/firefox_top_level_about_blank.h), which checks it again.
bool MayScriptFirefoxAboutBlank(const PermissionsData& permissions,
                                int tab_id,
                                content::RenderFrameHost& frame);

}  // namespace extensions

#endif  // EXTENSIONS_BROWSER_FIREFOX_ABOUT_BLANK_H_
