// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_FIREFOX_BROWSER_OBJECT_H_
#define EXTENSIONS_RENDERER_FIREFOX_BROWSER_OBJECT_H_

#include <string>

#include "base/functional/function_ref.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace extensions {

class ScriptContext;

// Firefox add-ons (dubna's webextensions/README.md): in the pages of a
// Manifest V2 add-on, Firefox's browser.cookies and chrome.cookies are two
// objects, so an add-on may replace chrome.cookies.getAllCookieStores with a
// function that calls browser.cookies.getAllCookieStores(). Chromium has one
// object under both names, where that function calls itself without end.
//
// chrome keeps Chromium's object, the one that the custom bindings and
// lastError work on. browser gets another object from the same template the
// first time it is asked for an API, which has nothing of what the add-on set
// on chrome's. Both share what belongs to the API and not to the object: the
// custom bindings, which load once in a context, lastError, and each event's
// listeners (bindings/firefox_event_object.h).
//
// In a content script, and in every context of a Manifest V3 add-on, Firefox
// has one object under both names too (ExtensionContent.sys.mjs' chromeObj,
// ExtensionPageChild.sys.mjs), so those keep Chromium's.

// Whether browser is chrome itself in `script_context`: in those contexts of a
// Firefox add-on. The first call for a context makes it so. `chrome` is the
// global chrome. A browser that a script set stays.
bool ShareFirefoxBrowserObject(const ScriptContext& script_context,
                               v8::Local<v8::Object> chrome);

// Marks `browser`, the global browser of `script_context`, as one with objects
// of its own, if the context is such a page. `chrome` is the global chrome: an
// add-on's page can have set browser to it.
void MarkFirefoxBrowserObject(const ScriptContext& script_context,
                              v8::Local<v8::Object> chrome,
                              v8::Local<v8::Object> browser);

// Whether `object`, a global browser or chrome in `context`, has the mark.
bool IsFirefoxBrowserObject(v8::Local<v8::Context> context,
                            v8::Local<v8::Object> object);

// The object that a marked browser has for the API `api_name`, where chrome
// has `chrome_api`. `create_api` makes an API's object from its template.
v8::Local<v8::Object> GetFirefoxBrowserApi(
    ScriptContext& script_context,
    const std::string& api_name,
    v8::Local<v8::Object> chrome_api,
    base::FunctionRef<v8::Local<v8::Object>(const std::string&)> create_api);

// The object GetFirefoxBrowserApi() made for `chrome_api`, or an empty handle.
v8::Local<v8::Object> FindFirefoxBrowserApi(v8::Local<v8::Context> context,
                                            v8::Local<v8::Object> chrome_api);

// Takes chrome and browser off the window of `script_context`, a content
// script's, and leaves both names to its scripts, for an add-on that needs that
// (kNeedsNoWindowChrome). In Firefox every content script has it so: the two
// are on a global object of its own, whose prototype is the window. Here the
// window is the global object, so only a script's own constants can be on the
// one and not on the other. A script that declares such a name again would
// fail to load with them, as many do (`var browser = browser || chrome`).
void HideFirefoxWindowChrome(const ScriptContext& script_context);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_FIREFOX_BROWSER_OBJECT_H_
