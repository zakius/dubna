// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "third_party/blink/renderer/core/input/extension_mouse_down.h"

#include "base/time/time.h"
#include "third_party/blink/public/common/input/web_mouse_event.h"
#include "third_party/blink/renderer/bindings/core/v8/js_based_event_listener.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_mouse_event_init.h"
#include "third_party/blink/renderer/core/dom/document.h"
#include "third_party/blink/renderer/core/dom/element.h"
#include "third_party/blink/renderer/core/dom/events/event_listener_map.h"
#include "third_party/blink/renderer/core/dom/events/event_path.h"
#include "third_party/blink/renderer/core/dom/events/event_target.h"
#include "third_party/blink/renderer/core/dom/events/node_event_context.h"
#include "third_party/blink/renderer/core/dom/events/registered_event_listener.h"
#include "third_party/blink/renderer/core/dom/events/window_event_context.h"
#include "third_party/blink/renderer/core/event_type_names.h"
#include "third_party/blink/renderer/core/events/mouse_event.h"
#include "third_party/blink/renderer/core/frame/local_dom_window.h"
#include "third_party/blink/renderer/core/frame/local_frame.h"
#include "third_party/blink/renderer/core/frame/local_frame_view.h"
#include "third_party/blink/renderer/core/input/input_device_capabilities.h"
#include "third_party/blink/renderer/core/layout/hit_test_request.h"
#include "third_party/blink/renderer/core/page/event_with_hit_test_results.h"
#include "third_party/blink/renderer/platform/bindings/dom_wrapper_world.h"
#include "third_party/blink/renderer/platform/heap/garbage_collected.h"
#include "third_party/blink/renderer/platform/wtf/casting.h"
#include "ui/base/mojom/menu_source_type.mojom-blink.h"
#include "ui/gfx/geometry/point_conversions.h"

namespace blink {

namespace {

class ExtensionMouseDown final : public MouseEvent {
 public:
  ExtensionMouseDown(const MouseEventInit* initializer,
                     base::TimeTicks time_stamp)
      : MouseEvent(event_type_names::kMousedown,
                   initializer,
                   time_stamp,
                   kFromTouch) {}

  // Also keeps the event out of the page's window.event, when a content
  // script's listener makes the page's script run.
  bool CanBeDispatchedInWorld(const DOMWrapperWorld& world) const override {
    // Only extensions' worlds have a stable ID, the extension's: those of
    // content scripts and of user scripts. Chromium's own isolated worlds and
    // DevTools' have none.
    return world.IsIsolatedWorld() && !world.NonMainWorldStableId().empty();
  }
};

// Calls the extensions' listeners that `current_target` has for the capturing
// or the bubbling part of the dispatch.
void FireListeners(EventTarget& current_target,
                   EventTarget* target,
                   bool capture,
                   ExtensionMouseDown& event) {
  ExecutionContext* context = current_target.GetExecutionContext();
  EventListenerVector* listeners =
      current_target.GetEventListeners(event.type());
  if (!context || !listeners || event.PropagationStopped()) {
    return;
  }
  event.SetTarget(target);
  event.SetCurrentTarget(&current_target);
  if (&current_target == target) {
    event.SetEventPhase(Event::PhaseType::kAtTarget);
  } else {
    event.SetEventPhase(capture ? Event::PhaseType::kCapturingPhase
                                : Event::PhaseType::kBubblingPhase);
  }

  // A copy, since a listener can add and remove listeners.
  for (auto& registered : EventListenerVectorSnapshot(*listeners)) {
    if (event.ImmediatePropagationStopped()) {
      return;
    }
    auto* listener = DynamicTo<JSBasedEventListener>(registered->Callback());
    if (!listener || registered->Removed() ||
        registered->Capture() != capture ||
        !event.CanBeDispatchedInWorld(listener->GetWorldForInspector())) {
      continue;
    }
    if (registered->Once()) {
      current_target.removeEventListener(event.type(), listener, capture);
    }
    listener->Invoke(context, &event);
  }
}

// Dispatches `event` at `element`, in the DOM's order. Not with
// Node::DispatchEvent(), which does more that the page can see, whatever
// CanBeDispatchedInWorld() says: it removes the page's `once` listeners,
// starts its animations with an event trigger, counts the event in
// performance.eventCounts and runs default actions, such as opening a <select>.
void Dispatch(Element& element, ExtensionMouseDown& event) {
  event.SetTrusted(true);
  event.InitEventPath(element);
  EventPath& path = event.GetEventPath();
  if (path.IsEmpty()) {
    return;
  }
  path.EnsureWindowEventContext();
  LocalDOMWindow* window = path.GetWindowEventContext().Window();
  EventTarget* window_target = path.GetWindowEventContext().Target();

  if (window) {
    FireListeners(*window, window_target, /*capture=*/true, event);
  }
  for (wtf_size_t i = path.size(); i > 0; --i) {
    FireListeners(path[i - 1].GetNode(), path[i - 1].Target(),
                  /*capture=*/true, event);
  }
  for (wtf_size_t i = 0; i < path.size(); ++i) {
    FireListeners(path[i].GetNode(), path[i].Target(), /*capture=*/false,
                  event);
  }
  if (window) {
    FireListeners(*window, window_target, /*capture=*/false, event);
  }

  // What a listener that kept the event finds in it later.
  event.SetEventPhase(Event::PhaseType::kNone);
  event.SetCurrentTarget(nullptr);
  event.SetTarget(window_target);
}

}  // namespace

void SendExtensionMouseDown(LocalFrame& frame,
                            const WebMouseEvent& menu_event) {
  // A tap can open the menu too, on a highlighted text fragment. It has sent a
  // mousedown that everyone saw.
  if (menu_event.menu_source_type == ui::mojom::blink::MenuSourceType::kTouch) {
    return;
  }
  // The page's listeners for the gesture's mousemove can have removed the
  // frame.
  if (!frame.View()) {
    return;
  }

  // The element that EventHandler::SendContextMenuEvent() is about to find.
  // Read-only, so that :hover and :active stay as they are.
  HitTestRequest request(HitTestRequest::kReadOnly | HitTestRequest::kActive);
  PhysicalOffset position(frame.View()->ConvertFromRootFrame(
      gfx::ToFlooredPoint(menu_event.PositionInRootFrame())));
  Element* element =
      frame.GetDocument()
          ->PerformMouseEventHitTest(request, position, menu_event)
          .InnerElement();
  LocalDOMWindow* window =
      element ? element->GetDocument().domWindow() : nullptr;
  if (!window) {
    return;
  }

  MouseEventInit* initializer = MouseEventInit::Create();
  initializer->setBubbles(true);
  initializer->setCancelable(true);
  initializer->setComposed(true);
  initializer->setView(window);
  initializer->setDetail(1);
  MouseEvent::SetCoordinatesFromWebPointerProperties(
      menu_event.FlattenTransform(), window, initializer);
  // The right button, as before any other context menu. With the left one, an
  // extension could take it for the start of a click or a drag, whose mouseup
  // never comes.
  initializer->setButton(
      static_cast<int16_t>(WebPointerProperties::Button::kRight));
  initializer->setButtons(
      static_cast<uint16_t>(WebPointerProperties::Buttons::kRight));
  UIEventWithKeyState::SetFromWebInputEventModifiers(
      initializer,
      static_cast<WebInputEvent::Modifiers>(menu_event.GetModifiers()));
  initializer->setSourceCapabilities(
      window->GetInputDeviceCapabilities()->FiresTouchEvents(true));

  // Whether a content script cancels the event changes nothing: the page would
  // see the menu, or its contextmenu event, missing.
  Dispatch(*element, *MakeGarbageCollected<ExtensionMouseDown>(
                         initializer, menu_event.TimeStamp()));
}

}  // namespace blink
