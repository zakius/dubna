// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "third_party/blink/renderer/platform/bindings/firefox_page_view.h"

#include <algorithm>
#include <iterator>
#include <string_view>
#include <tuple>

#include "base/containers/span.h"
#include "third_party/blink/renderer/platform/bindings/script_wrappable.h"
#include "third_party/blink/renderer/platform/bindings/v8_binding.h"
#include "third_party/blink/renderer/platform/bindings/v8_dom_wrapper.h"
#include "third_party/blink/renderer/platform/bindings/v8_per_isolate_data.h"
#include "third_party/blink/renderer/platform/bindings/wrapper_type_info.h"
#include "v8/include/v8-array-buffer.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-typed-array.h"
#include "v8/include/v8-value.h"

namespace blink {

namespace {

// The interfaces whose objects, and those of the interfaces below them, every
// world of a document gets from the document itself, and whose attributes
// don't give one world an object that another world's script put there.
// FirefoxDOMObjectIn() checks that of each Event on its way to the page.
//
// Before you add one, look at every attribute and method of it that returns
// `any`, `object`, a callback or a promise: it has to return the current
// world's.
constexpr std::string_view kSharedInterfaces[] = {
    "AbstractRange",
    "Blob",
    "CSSRule",
    "CSSRuleList",
    "CSSStyleDeclaration",
    "Crypto",
    "DOMException",
    "DOMImplementation",
    "DOMRectList",
    "DOMRectReadOnly",
    "DOMStringMap",
    "DOMTokenList",
    "DataTransfer",
    "DataTransferItem",
    "DataTransferItemList",
    "Event",
    "FileList",
    "HTMLCollection",
    "History",
    "Location",
    "MediaList",
    "NamedNodeMap",
    "Navigator",
    "Node",
    "NodeList",
    "Performance",
    "Screen",
    "Selection",
    "Storage",
    "StyleSheet",
    "StyleSheetList",
    "ValidityState",
    "Window",
};

// More interfaces whose objects a content script's DOM functions take from the
// page. The same rule holds: such a function runs in the content script's
// world, and hands what it finds in the object to the content script. A Request
// isn't here, as its body can be a stream of any objects of the page.
constexpr std::string_view kTakenInterfaces[] = {
    "AbortSignal",     "CryptoKey", "DOMMatrixReadOnly", "DOMPointReadOnly",
    "FormData",        "Headers",   "ImageBitmap",       "Path2D",
    "URLSearchParams",
};

bool IsBelow(const WrapperTypeInfo* type,
             base::span<const std::string_view> interfaces) {
  for (; type; type = type->parent_class) {
    if (std::ranges::contains(interfaces,
                              std::string_view(type->interface_name))) {
      return true;
    }
  }
  return false;
}

// No script sees a private key, and no trap runs for one.
v8::Local<v8::Private> ViewedKey(v8::Isolate* isolate) {
  return v8::Private::ForApi(
      isolate, V8AtomicString(isolate, "dubnaFirefoxViewedObject"));
}

}  // namespace

void SetFirefoxViewedObject(v8::Local<v8::Context> context,
                            v8::Local<v8::Object> view,
                            v8::Local<v8::Object> original,
                            v8::Local<v8::Object> page_object) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::TryCatch try_catch(isolate);
  v8::Local<v8::Value> parts[] = {original, page_object};
  std::ignore =
      view->SetPrivate(context, ViewedKey(isolate),
                       v8::Array::New(isolate, parts, std::size(parts)));
}

v8::Local<v8::Object> FirefoxViewedObject(v8::Isolate* isolate,
                                          v8::Local<v8::Value> value,
                                          v8::Local<v8::Context>* page) {
  if (!value->IsProxy() || !isolate->InContext()) {
    return v8::Local<v8::Object>();
  }
  v8::TryCatch try_catch(isolate);
  v8::Local<v8::Context> context = isolate->GetCurrentContext();
  v8::Local<v8::Value> parts;
  v8::Local<v8::Value> original;
  v8::Local<v8::Value> page_object;
  if (!value.As<v8::Object>()
           ->GetPrivate(context, ViewedKey(isolate))
           .ToLocal(&parts) ||
      !parts->IsArray() ||
      !parts.As<v8::Array>()->Get(context, 0).ToLocal(&original) ||
      !parts.As<v8::Array>()->Get(context, 1).ToLocal(&page_object)) {
    return v8::Local<v8::Object>();
  }
  if (page) {
    *page = page_object.As<v8::Object>()->GetCreationContextChecked(isolate);
  }
  return original.As<v8::Object>();
}

v8::Local<v8::Object> FirefoxViewedWrapper(v8::Isolate* isolate,
                                           const WrapperTypeInfo* type,
                                           v8::Local<v8::Value> value) {
  v8::Local<v8::Object> original = FirefoxViewedObject(isolate, value);
  if (original.IsEmpty() ||
      !V8PerIsolateData::From(isolate)->HasInstance(type, original)) {
    return v8::Local<v8::Object>();
  }
  // `type` may be one above the object's own.
  const WrapperTypeInfo* own_type = ToWrapperTypeInfo(original);
  return IsBelow(own_type, kSharedInterfaces) ||
                 IsBelow(own_type, kTakenInterfaces)
             ? original
             : v8::Local<v8::Object>();
}

v8::Local<v8::Object> NewFirefoxBufferView(
    v8::Local<v8::ArrayBufferView> view,
    v8::Local<v8::ArrayBuffer> buffer) {
  // A view that is beyond the end of its buffer, which shrank, has no bytes but
  // keeps its offset.
  const size_t offset = view->ByteLength() == 0 ? 0 : view->ByteOffset();
  if (view->IsDataView()) {
    return v8::DataView::New(buffer, offset, view->ByteLength());
  }
  const size_t length = view.As<v8::TypedArray>()->Length();
  if (view->IsUint8Array()) {
    return v8::Uint8Array::New(buffer, offset, length);
  }
  if (view->IsUint8ClampedArray()) {
    return v8::Uint8ClampedArray::New(buffer, offset, length);
  }
  if (view->IsInt8Array()) {
    return v8::Int8Array::New(buffer, offset, length);
  }
  if (view->IsUint16Array()) {
    return v8::Uint16Array::New(buffer, offset, length);
  }
  if (view->IsInt16Array()) {
    return v8::Int16Array::New(buffer, offset, length);
  }
  if (view->IsUint32Array()) {
    return v8::Uint32Array::New(buffer, offset, length);
  }
  if (view->IsInt32Array()) {
    return v8::Int32Array::New(buffer, offset, length);
  }
  if (view->IsFloat16Array()) {
    return v8::Float16Array::New(buffer, offset, length);
  }
  if (view->IsFloat32Array()) {
    return v8::Float32Array::New(buffer, offset, length);
  }
  if (view->IsFloat64Array()) {
    return v8::Float64Array::New(buffer, offset, length);
  }
  if (view->IsBigInt64Array()) {
    return v8::BigInt64Array::New(buffer, offset, length);
  }
  CHECK(view->IsBigUint64Array());
  return v8::BigUint64Array::New(buffer, offset, length);
}

v8::Local<v8::Value> FirefoxViewedBuffer(v8::Isolate* isolate,
                                         v8::Local<v8::Value> value) {
  v8::Local<v8::Object> original = FirefoxViewedObject(isolate, value);
  if (original.IsEmpty()) {
    return value;
  }
  v8::Local<v8::ArrayBufferView> view;
  if (original->IsArrayBufferView()) {
    view = original.As<v8::ArrayBufferView>();
    original = view->GetBuffer();
  }
  // Two objects of a buffer that can be resized would each keep its own length.
  if (!original->IsArrayBuffer() ||
      original.As<v8::ArrayBuffer>()->IsImmutable() ||
      original.As<v8::ArrayBuffer>()->IsResizableByUserJavaScript()) {
    return value;
  }
  v8::Local<v8::ArrayBuffer> buffer = v8::ArrayBuffer::New(
      isolate, original.As<v8::ArrayBuffer>()->GetBackingStore());
  return view.IsEmpty() ? v8::Local<v8::Object>(buffer)
                        : NewFirefoxBufferView(view, buffer);
}

v8::Local<v8::Value> FirefoxViewedBody(v8::Isolate* isolate,
                                       v8::Local<v8::Value> body) {
  constexpr std::string_view kBodies[] = {"Blob", "FormData",
                                          "URLSearchParams"};
  v8::Local<v8::Object> original = FirefoxViewedObject(isolate, body);
  if (original.IsEmpty()) {
    return body;
  }
  return V8DOMWrapper::IsWrapper(isolate, original) &&
                 IsBelow(ToWrapperTypeInfo(original), kBodies)
             ? v8::Local<v8::Value>(original)
             : FirefoxViewedBuffer(isolate, body);
}

bool IsSharedFirefoxType(const WrapperTypeInfo* type) {
  return IsBelow(type, kSharedInterfaces);
}

}  // namespace blink
