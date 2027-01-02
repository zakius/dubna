// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef THIRD_PARTY_BLINK_PUBLIC_WEB_WEB_FIREFOX_PAGE_OBJECTS_H_
#define THIRD_PARTY_BLINK_PUBLIC_WEB_WEB_FIREFOX_PAGE_OBJECTS_H_

#include <string_view>

#include "third_party/blink/public/platform/web_common.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace blink {

// Firefox add-ons (dubna): what extensions/renderer/firefox_page_objects.cc
// needs from the DOM, and what firefox_open_pages.cc needs.

// Lets DOM functions take `view`, a content script's Proxy, as the page's
// `original` (renderer/platform/bindings/firefox_page_view.h). `page_object` is
// any object of the context of the page that `view` is for.
BLINK_EXPORT void SetFirefoxPageView(v8::Local<v8::Context> context,
                                     v8::Local<v8::Object> view,
                                     v8::Local<v8::Object> original,
                                     v8::Local<v8::Object> page_object);

// Makes in the current context a view of the same kind and part of `buffer` as
// `view` is of its own.
BLINK_EXPORT v8::Local<v8::Object> NewFirefoxPageBufferView(
    v8::Local<v8::ArrayBufferView> view,
    v8::Local<v8::ArrayBuffer> buffer);

// Whether `context` is a page's own, not one of an extension or a worker.
BLINK_EXPORT bool IsFirefoxPageContext(v8::Local<v8::Context> context);

// Whether the page of `context` may use `object`: false for the window and the
// location of another origin. V8's API asks for some functions and not for
// others, such as GetPrototype().
BLINK_EXPORT bool FirefoxPageMayUse(v8::Local<v8::Context> context,
                                    v8::Local<v8::Object> object);

// The context of the page that `object`, one that the page of `context` can
// get, is from: a frame's for the frame's window. Empty if the frame is gone or
// of another origin.
BLINK_EXPORT v8::Local<v8::Context> FirefoxPageContextOf(
    v8::Local<v8::Context> context,
    v8::Local<v8::Object> object);

// Whether `object`'s document is still the one in its frame.
BLINK_EXPORT bool HasFirefoxPageFrame(v8::Local<v8::Object> object);

// The object that `context`'s world has for the DOM object `object` of another
// world. Empty if `object` is no DOM object, or one that only its own world may
// have: one that the document doesn't give to every world anyway, such as an
// XMLHttpRequest, which may have more rights, or a TreeWalker, whose `filter`
// is its maker's function. Empty too if the object's frame is gone.
BLINK_EXPORT v8::Local<v8::Object> FirefoxDOMObjectIn(
    v8::Local<v8::Context> context,
    v8::Local<v8::Object> object);

// An InvalidStateError of `context`'s world, or an empty handle if none can be
// made, as when the script is being stopped.
BLINK_EXPORT v8::Local<v8::Value> FirefoxInvalidStateError(
    v8::Local<v8::Context> context,
    std::string_view message);

// Ends the isolated world of `context` in its page, as if the page had gone:
// its timers, listeners and observers never run again, its promises settle no
// more once those that are due have run, and a function that it exported to the
// page is a dead object. What it added to the page stays. Nobody may ask for the
// world again: Blink would make it anew.
BLINK_EXPORT void EndFirefoxWorld(v8::Local<v8::Context> context);

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_PUBLIC_WEB_WEB_FIREFOX_PAGE_OBJECTS_H_
