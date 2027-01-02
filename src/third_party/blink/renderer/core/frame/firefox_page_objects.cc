// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "third_party/blink/public/web/web_firefox_page_objects.h"

#include <utility>

#include "third_party/blink/renderer/bindings/core/v8/binding_security.h"
#include "third_party/blink/renderer/bindings/core/v8/js_based_event_listener.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_binding_for_core.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_event.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_location.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_throw_dom_exception.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_window.h"
#include "third_party/blink/renderer/bindings/core/v8/window_proxy.h"
#include "third_party/blink/renderer/bindings/core/v8/window_proxy_manager.h"
#include "third_party/blink/renderer/core/dom/events/event.h"
#include "third_party/blink/renderer/core/dom/events/event_target.h"
#include "third_party/blink/renderer/core/dom/events/registered_event_listener.h"
#include "third_party/blink/renderer/core/dom/node.h"
#include "third_party/blink/renderer/core/dom/shadow_including_tree_order_traversal.h"
#include "third_party/blink/renderer/core/events/message_event.h"
#include "third_party/blink/renderer/core/frame/dom_window.h"
#include "third_party/blink/renderer/core/frame/firefox_page_objects.h"
#include "third_party/blink/renderer/core/frame/local_dom_window.h"
#include "third_party/blink/renderer/core/frame/local_frame.h"
#include "third_party/blink/renderer/core/frame/location.h"
#include "third_party/blink/renderer/platform/bindings/dom_wrapper_world.h"
#include "third_party/blink/renderer/platform/bindings/exception_code.h"
#include "third_party/blink/renderer/platform/bindings/firefox_page_view.h"
#include "third_party/blink/renderer/platform/bindings/script_state.h"
#include "third_party/blink/renderer/platform/bindings/script_wrappable.h"
#include "third_party/blink/renderer/platform/bindings/v8_dom_wrapper.h"
#include "third_party/blink/renderer/platform/bindings/wrapper_type_info.h"
#include "third_party/blink/renderer/platform/heap/collection_support/heap_vector.h"
#include "third_party/blink/renderer/platform/wtf/text/atomic_string.h"
#include "third_party/blink/renderer/platform/wtf/text/wtf_string.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-object.h"

namespace blink {

bool LeadsToFirefoxPageObjectsOnly(Event& event) {
  const auto is_of_page = [](EventTarget* target) {
    return !target || target->ToNode() || target->ToDOMWindow();
  };
  auto* message = DynamicTo<MessageEvent>(event);
  return is_of_page(event.RawTarget()) && is_of_page(event.currentTarget()) &&
         is_of_page(event.relatedTarget()) &&
         (!message ||
          (is_of_page(message->source()) && message->ports().empty()));
}

void SetFirefoxPageView(v8::Local<v8::Context> context,
                        v8::Local<v8::Object> view,
                        v8::Local<v8::Object> original,
                        v8::Local<v8::Object> page_object) {
  SetFirefoxViewedObject(context, view, original, page_object);
}

v8::Local<v8::Object> NewFirefoxPageBufferView(
    v8::Local<v8::ArrayBufferView> view,
    v8::Local<v8::ArrayBuffer> buffer) {
  return NewFirefoxBufferView(view, buffer);
}

bool IsFirefoxPageContext(v8::Local<v8::Context> context) {
  ScriptState* state =
      ScriptState::MaybeFrom(v8::Isolate::GetCurrent(), context);
  return state && state->World().IsMainWorld() && ToLocalDOMWindow(state);
}

bool FirefoxPageMayUse(v8::Local<v8::Context> context,
                       v8::Local<v8::Object> object) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  const LocalDOMWindow* page = ToLocalDOMWindow(context);
  if (const DOMWindow* window = V8Window::ToWrappable(isolate, object)) {
    return page && BindingSecurity::ShouldAllowAccessTo(page, window);
  }
  if (const Location* location = V8Location::ToWrappable(isolate, object)) {
    return page && BindingSecurity::ShouldAllowAccessTo(page, location);
  }
  // V8 refuses every access to a window between two documents.
  return !object->GetCreationContext(isolate).IsEmpty();
}

v8::Local<v8::Context> FirefoxPageContextOf(v8::Local<v8::Context> context,
                                            v8::Local<v8::Object> object) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  if (!FirefoxPageMayUse(context, object)) {
    return v8::Local<v8::Context>();
  }
  const LocalDOMWindow* owner = nullptr;
  if (const DOMWindow* window = V8Window::ToWrappable(isolate, object)) {
    owner = DynamicTo<LocalDOMWindow>(window);
  } else if (v8::Local<v8::Context> creation_context;
             object->GetCreationContext(isolate).ToLocal(&creation_context)) {
    owner = ToLocalDOMWindow(creation_context);
  }
  // A window that was navigated has no frame.
  ScriptState* state =
      owner ? ToScriptStateForMainWorld(owner->GetFrame()) : nullptr;
  return state && state->ContextIsValid() &&
                 BindingSecurity::ShouldAllowAccessToV8Context(
                     context, state->GetContext())
             ? state->GetContext()
             : v8::Local<v8::Context>();
}

bool HasFirefoxPageFrame(v8::Local<v8::Object> object) {
  v8::Local<v8::Context> context;
  if (!object->GetCreationContext(v8::Isolate::GetCurrent())
           .ToLocal(&context)) {
    return false;
  }
  const LocalDOMWindow* window = ToLocalDOMWindow(context);
  return window && window->GetFrame();
}

v8::Local<v8::Object> FirefoxDOMObjectIn(v8::Local<v8::Context> context,
                                         v8::Local<v8::Object> object) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  ScriptState* state = ScriptState::MaybeFrom(isolate, context);
  if (!state || !state->ContextIsValid() ||
      !V8DOMWrapper::IsWrapper(isolate, object)) {
    return v8::Local<v8::Object>();
  }
  ScriptWrappable* wrappable = ToAnyScriptWrappable(isolate, object);
  if (!wrappable || !IsSharedFirefoxType(ToWrapperTypeInfo(wrappable))) {
    return v8::Local<v8::Object>();
  }
  if (Event* event = V8Event::ToWrappable(isolate, object);
      event && state->World().IsMainWorld() &&
      !LeadsToFirefoxPageObjectsOnly(*event)) {
    return v8::Local<v8::Object>();
  }
  // An object belongs to its own frame in every world, so that it has that
  // frame's prototypes, whichever frame's script comes upon it first. A window
  // finds its frame itself. Every frame may have a window and its location.
  if (!V8Window::HasInstance(isolate, object)) {
    v8::Local<v8::Context> creation_context;
    const LocalDOMWindow* owner =
        object->GetCreationContext(isolate).ToLocal(&creation_context)
            ? ToLocalDOMWindow(creation_context)
            : nullptr;
    state =
        owner ? ToScriptState(owner->GetFrame(), state->World()) : nullptr;
    if (!state || !state->ContextIsValid() ||
        (!V8Location::HasInstance(isolate, object) &&
         !BindingSecurity::ShouldAllowAccessToV8Context(context,
                                                        state->GetContext()))) {
      return v8::Local<v8::Object>();
    }
  }
  v8::Context::Scope scope(state->GetContext());
  v8::TryCatch try_catch(isolate);
  // Null for the window of a frame that is gone.
  v8::Local<v8::Value> wrapper = wrappable->ToV8(state);
  return !wrapper.IsEmpty() && wrapper->IsObject() ? wrapper.As<v8::Object>()
                                                   : v8::Local<v8::Object>();
}

v8::Local<v8::Value> FirefoxInvalidStateError(v8::Local<v8::Context> context,
                                              std::string_view message) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  ScriptState* state = ScriptState::MaybeFrom(isolate, context);
  if (!state || !state->ContextIsValid()) {
    return v8::Local<v8::Value>();
  }
  v8::Context::Scope scope(context);
  return V8ThrowDOMException::CreateOrEmpty(
      isolate, DOMExceptionCode::kInvalidStateError, String::FromUtf8(message));
}

namespace {

void RemoveListenersOfWorld(EventTarget& target, const DOMWrapperWorld& world) {
  for (const AtomicString& type : target.EventTypes()) {
    HeapVector<std::pair<Member<JSBasedEventListener>, bool>> listeners;
    for (const auto& registered : *target.GetEventListeners(type)) {
      auto* listener = DynamicTo<JSBasedEventListener>(registered->Callback());
      if (listener && &listener->GetWorldForInspector() == &world) {
        listeners.emplace_back(listener, registered->Capture());
      }
    }
    for (const auto& [listener, capture] : listeners) {
      target.removeEventListener(type, listener.Get(), capture);
    }
  }
}

}  // namespace

void EndFirefoxWorld(v8::Local<v8::Context> context) {
  LocalFrame* frame = ToLocalFrameIfNotDetached(context);
  if (!frame) {
    return;
  }
  DOMWrapperWorld& world =
      ScriptState::From(v8::Isolate::GetCurrent(), context)->World();
  CHECK(world.IsIsolatedWorld());
  // They would never run again, but a wheel listener that isn't passive would
  // still hold up every scroll.
  RemoveListenersOfWorld(*frame->DomWindow(), world);
  for (Node& node : ShadowIncludingTreeOrderTraversal::InclusiveDescendantsOf(
           *frame->GetDocument())) {
    RemoveListenersOfWorld(node, world);
  }
  frame->GetWindowProxyManager()
      ->GetWindowProxyMaybeUninitialized(world)
      ->ClearForNavigation();
}

}  // namespace blink
