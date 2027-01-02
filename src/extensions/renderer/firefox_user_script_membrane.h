// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_FIREFOX_USER_SCRIPT_MEMBRANE_H_
#define EXTENSIONS_RENDERER_FIREFOX_USER_SCRIPT_MEMBRANE_H_

#include <string_view>

#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): what a Manifest V2 user
// script and its add-on's api_script pass each other, as Firefox's
// child/ext-userScripts-content.js has it.
//
// The api_script runs in the content scripts' world, with their extension APIs,
// and the user script in a world of its own, with none. An object of one world
// must never reach the other as it is (firefox_membrane.h). Every value that
// crosses goes through this file, which gives the other world its own object
// instead.
//
// To the api_script:
// - a function, a class's DOM object and the user script's global become a view:
//   a Proxy whose traps act on the original in its own world;
// - an array, a plain object, a Date, a Map and the like become a copy, without
//   what Firefox hides: functions, getters, Proxies and names of
//   Object.prototype's. Its `wrappedJSObject` is a view of all of it;
// - a Proxy becomes an empty object or array, with a `wrappedJSObject` too;
// - a DOM node, the window and a promise become the api_script's world's own;
// - a view of the page's object (firefox_page_objects.h) becomes the
//   api_script's.
//
// To the user script, as in Firefox: only primitives, DOM nodes, the window, the
// page's objects and what came from the user script, whose view or copy turns
// back into the original. defineGlobals() and export() make the user script's
// own functions, objects and arrays that stand for the api_script's.

// The object that the onBeforeScript listeners in `api`, the content scripts'
// context, get for the user script of the context `user`: {metadata,
// defineGlobals, export, global}. `metadata` is the registered scriptMetadata,
// as JSON.
v8::Local<v8::Object> CreateFirefoxUserScriptObject(v8::Local<v8::Context> api,
                                                    v8::Local<v8::Context> user,
                                                    std::string_view metadata);

// An api_script's cloneInto() and exportFunction() (firefox_page_objects.h)
// with a user script's object as the target: sets `result` to
// what that script's export() returns for `value`, or to an empty handle with
// an error thrown. With a `name`, the target gets the result as that property.
// Returns false if the target isn't a user script's.
bool ExportToFirefoxUserScript(
    v8::Local<v8::Context> api,
    v8::Local<v8::Value> value,
    v8::Local<v8::Value> target,
    v8::Local<v8::Value>* result,
    v8::Local<v8::Value> name = v8::Local<v8::Value>());

// For cloneInto() of `object`, the api_script's copy or view of a user script's
// object: as in Firefox, the clone has what the copy hides. Returns whether the
// original is an array or a plain object, and then sets `object` to the view
// that shows all of it, `original` to the original and `user` to its context.
bool ReadWholeFirefoxUserScriptObject(v8::Local<v8::Context> api,
                                      v8::Local<v8::Object>* object,
                                      v8::Local<v8::Object>* original,
                                      v8::Local<v8::Context>* user);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_FIREFOX_USER_SCRIPT_MEMBRANE_H_
