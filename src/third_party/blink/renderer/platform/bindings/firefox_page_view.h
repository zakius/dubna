// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef THIRD_PARTY_BLINK_RENDERER_PLATFORM_BINDINGS_FIREFOX_PAGE_VIEW_H_
#define THIRD_PARTY_BLINK_RENDERER_PLATFORM_BINDINGS_FIREFOX_PAGE_VIEW_H_

#include "third_party/blink/renderer/platform/platform_export.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace blink {

struct WrapperTypeInfo;

// Firefox add-ons (dubna): in Firefox a content script may pass an unwrapped
// object, `node.wrappedJSObject` or what cloneInto() returned, to any DOM
// function. Here that object is a Proxy that shows the page's
// (extensions/renderer/firefox_page_objects.h), and the bindings and the
// serializer ask below what it shows. Only the content scripts of a Firefox
// add-on have such a Proxy.
//
// The bindings mustn't take the Proxy itself for a DOM object: it has no
// internal fields.

// `page_object` is any object of the page's context that `view` is for.
PLATFORM_EXPORT void SetFirefoxViewedObject(v8::Local<v8::Context> context,
                                            v8::Local<v8::Object> view,
                                            v8::Local<v8::Object> original,
                                            v8::Local<v8::Object> page_object);

// The page's object that `value` shows, or an empty handle. Sets `page` to the
// context of the page.
PLATFORM_EXPORT v8::Local<v8::Object> FirefoxViewedObject(
    v8::Isolate* isolate,
    v8::Local<v8::Value> value,
    v8::Local<v8::Context>* page = nullptr);

// The page's wrapper if `value` shows a DOM object that is a `type` and that a
// function of another world may have, else an empty handle.
PLATFORM_EXPORT v8::Local<v8::Object> FirefoxViewedWrapper(
    v8::Isolate* isolate,
    const WrapperTypeInfo* type,
    v8::Local<v8::Value> value);

// `value`, or if it shows an ArrayBuffer of the page or a view of one, such an
// object of the current context with the same bytes. A DOM function may keep it
// or return it, so it mustn't be the page's own.
PLATFORM_EXPORT v8::Local<v8::Value> FirefoxViewedBuffer(
    v8::Isolate* isolate,
    v8::Local<v8::Value> value);

// A view of the same kind and part of `buffer` as `view` is of its own, in the
// current context.
PLATFORM_EXPORT v8::Local<v8::Object> NewFirefoxBufferView(
    v8::Local<v8::ArrayBufferView> view,
    v8::Local<v8::ArrayBuffer> buffer);

// `body`, or the page's object if `body` shows one that the body of a Request or
// Response can be made from. Blink reads that argument without the bindings.
PLATFORM_EXPORT v8::Local<v8::Value> FirefoxViewedBody(
    v8::Isolate* isolate,
    v8::Local<v8::Value> body);

// Whether every world of a document gets the objects of `type` from the
// document itself.
PLATFORM_EXPORT bool IsSharedFirefoxType(const WrapperTypeInfo* type);

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_PLATFORM_BINDINGS_FIREFOX_PAGE_VIEW_H_
