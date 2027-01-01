// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_FIREFOX_PAGE_OBJECTS_H_
#define EXTENSIONS_RENDERER_FIREFOX_PAGE_OBJECTS_H_

#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace extensions {

class ScriptContext;

// Firefox add-ons (dubna's webextensions/README.md): how a content script uses
// its page's own objects, as in Firefox: `wrappedJSObject` of the window, of a
// DOM object and of an interface, and the globals cloneInto(),
// exportFunction(), createObjectIn() and XPCNativeWrapper.
//
// The page is hostile. What crosses, in either direction and by every way
// (argument, `this`, result, exception, property, promise), goes through two
// functions of firefox_page_objects.cc:
//
// To the content script:
// - a primitive;
// - what the content script gave the page, as the original;
// - to an exported function: a DOM object of the content script's own world;
// - everything else as a view (firefox_membrane.h), also a DOM object that the
//   script reads from a view. DOM functions take such a view as the DOM object.
//
// To the page:
// - a primitive;
// - what came from the page, as the original;
// - a DOM object that the document gives to every world anyway
//   (web_firefox_page_objects.h), as the page's own;
// - a promise, as one of the page's that settles with the same. In Firefox
//   `window.Promise` is the page's, and here it is the content script's;
// - the two functions with which V8 settles a promise, as exported ones, so that
//   `await` takes the page's promises;
// - everything else as an opaque object: a Proxy of the page's world that
//   throws on every access.
//
// An exported function, a clone and a made object are of the realm of the window
// that the content script names, which a frame's script can change like its own.
// A window or location of another origin is no target, and no argument for an
// exported function unless it was exported with `allowCrossOriginArguments`.
//
// So the page never holds an object of the content script's world, not even
// its error. Code here that the page can call, or that calls the page, reads no
// property that the page can change, except where it means to.

// A user script is the content script in all of the above. One of Manifest V2
// has only `wrappedJSObject` and XPCNativeWrapper: the other three functions are
// its api_script's to give.

// Gives these to `script_context` if it is a content script or a user script of
// a Firefox add-on. In Firefox the add-on's own pages don't have them.
void AddFirefoxPageObjects(ScriptContext* script_context);

// What the script of `other` gets for `object`, the view that the script of
// `owner` in the same document has of a page's object: its own DOM object or
// window, as in Firefox, else its own view. Undefined if the document is gone,
// and an empty handle if `object` is no such view.
v8::Local<v8::Value> FirefoxPageObjectFor(v8::Local<v8::Context> owner,
                                          v8::Local<v8::Context> other,
                                          v8::Local<v8::Object> object);

// Whether cloneInto() copies the properties of `object`: V8 doesn't know it as
// an object of a kind of its own. A page or a script can give any object
// another name with Symbol.toStringTag. True for a Map or a Set too, and for an
// iterator.
bool IsPlainFirefoxObject(v8::Local<v8::Object> object);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_FIREFOX_PAGE_OBJECTS_H_
