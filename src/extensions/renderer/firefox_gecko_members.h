// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_FIREFOX_GECKO_MEMBERS_H_
#define EXTENSIONS_RENDERER_FIREFOX_GECKO_MEMBERS_H_

namespace extensions {

class ScriptContext;

// Gives the context of a Firefox add-on's page, content script or user script
// what only Gecko has in the DOM and add-ons use without asking for it first:
// - Element's scrollTopMax and scrollLeftMax, and the window's scrollMaxX and
//   scrollMaxY.
// - The window's mozInnerScreenX and mozInnerScreenY.
// - Event's originalTarget and explicitOriginalTarget.
// - KeyboardEvent's DOM_VK_ constants.
//
// Web pages and other extensions don't get these, as a page could tell the
// browser by them.
void AddFirefoxGeckoMembers(ScriptContext* script_context);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_FIREFOX_GECKO_MEMBERS_H_
