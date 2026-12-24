// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_FIREFOX_FUNCTION_ERRORS_H_
#define EXTENSIONS_BROWSER_FIREFOX_FUNCTION_ERRORS_H_

#include <string>

#include "base/values.h"

namespace extensions {

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): where Firefox and
// Chromium both refuse a call, a Firefox add-on gets Firefox's error text,
// which add-ons and Firefox's tests compare. ExtensionFunction calls this
// with the error of each function that fails, before it answers the add-on;
// the text of other extensions stays Chromium's. The texts it replaces:
//
// - "No tab with id: <id>." is Firefox's "Invalid tab ID: <id>", and
//   "No window with id: <id>." is "Invalid window ID: <id>", in every API.
// - executeScript(), insertCSS() and removeCSS() of the tabs and the scripting
//   API, and userScripts.execute(), on a page the add-on may not script:
//   "Missing host permission for the tab", with " or frames" unless the call
//   is for the top frame alone (ext-tabs-base.js). A refusal of the add-on's
//   own page stays Chromium's: Firefox allows it.
// - An action's setBadgeBackgroundColor() and setBadgeTextColor() with a
//   string that isn't a colour: 'Invalid badge background color: "<color>"'.
// - An action's setPopup() with a page outside the add-on: "Access denied for
//   URL <url>".
// - A function that needs a user gesture, called without one:
//   "<function> may only be called from a user input handler".
// - downloads.download() with a filename that the API refuses: "filename must
//   not be empty", "... an absolute path", "... contain back-references (..)"
//   or "... contain illegal characters"; with a header that an add-on may not
//   set: "Forbidden request header name".
// - search.query() and search.search() with both a tabId and a disposition:
//   Chromium's text without its full stop.
// - windows.create() and windows.update() with a state that can't go with a
//   position or a size: '"state": "<state>" may not be combined with "left",
//   "top", "width", or "height"'.
// - permissions.request(), remove() and contains() with a permission or an
//   origin that isn't one: "Type error for parameter permissions (...)".
// - management.get() and setEnabled() with an unknown ID: "No such addon
//   <id>"; setEnabled() of an add-on that a policy keeps on, and what
//   uninstallSelf() refuses: ext-management.js's texts.
// - declarativeNetRequest with an ID used twice, a regexFilter that isn't
//   valid, an unknown ruleset, or more rules, regexFilter rules or disabled
//   static rules than it allows: ExtensionDNR.sys.mjs's texts.
//
// `function_name` is the function's ("tabs.executeScript"), null in tests,
// `args` its arguments (null when it has none) and `extension` the caller,
// null for a web page's call.
void SetFirefoxFunctionError(const Extension* extension,
                             const char* function_name,
                             const base::ListValue* args,
                             std::string& error);

}  // namespace extensions

#endif  // EXTENSIONS_BROWSER_FIREFOX_FUNCTION_ERRORS_H_
