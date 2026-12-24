// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_FIREFOX_DEVTOOLS_PAGE_H_
#define EXTENSIONS_RENDERER_FIREFOX_DEVTOOLS_PAGE_H_

namespace extensions {

class ScriptContext;

// Firefox add-ons (dubna's webextensions/README.md): whether `script_context`
// is a Firefox add-on's page in DevTools: its devtools page, a panel or a
// sidebar. As in Firefox, such a page doesn't get the messages and ports of the
// add-on's content scripts, which are for the background and the other pages.
bool IsFirefoxDevToolsPage(const ScriptContext& script_context);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_FIREFOX_DEVTOOLS_PAGE_H_
