// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_API_FIREFOX_MENU_OVERRIDE_CONTEXT_H_
#define EXTENSIONS_RENDERER_API_FIREFOX_MENU_OVERRIDE_CONTEXT_H_

#include "v8/include/v8-forward.h"

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): menus.overrideContext(),
// as Firefox's child/ext-menus.js has it. A page of the add-on calls it in
// its contextmenu event, and the context menu that opens then shows the
// add-on's own items: for the page ({}), before the usual menu
// ({showDefaults: true}), or for a tab or a bookmark that the page draws,
// where other add-ons' items for it follow ({context: "tab", tabId},
// {context: "bookmark", bookmarkId}).
//
// OverrideFirefoxMenuContext(contextOptions), with options that fit the
// schema, throws Firefox's errors for options that don't fit together and
// for a context without its permission. Else it hands the override to Blink
// (web_firefox_menu_override.h), which sends it with that menu.
void OverrideFirefoxMenuContext(
    const v8::FunctionCallbackInfo<v8::Value>& args);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_API_FIREFOX_MENU_OVERRIDE_CONTEXT_H_
