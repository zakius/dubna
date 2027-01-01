// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "third_party/blink/renderer/core/frame/firefox_gecko_members.h"

#include <optional>

#include "third_party/blink/public/web/web_firefox_gecko_members.h"
#include "third_party/blink/renderer/bindings/core/v8/script_value.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_binding_for_core.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_element.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_event.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_event_target.h"
#include "third_party/blink/renderer/core/dom/document.h"
#include "third_party/blink/renderer/core/dom/element.h"
#include "third_party/blink/renderer/core/dom/events/event.h"
#include "third_party/blink/renderer/core/dom/events/event_path.h"
#include "third_party/blink/renderer/core/dom/shadow_root.h"
#include "third_party/blink/renderer/core/execution_context/execution_context.h"
#include "third_party/blink/renderer/core/frame/local_dom_window.h"
#include "third_party/blink/renderer/core/frame/local_frame.h"
#include "third_party/blink/renderer/core/frame/local_frame_view.h"
#include "third_party/blink/renderer/core/layout/adjust_for_absolute_zoom.h"
#include "third_party/blink/renderer/core/layout/layout_box.h"
#include "third_party/blink/renderer/core/paint/paint_layer_scrollable_area.h"
#include "third_party/blink/renderer/platform/bindings/dom_wrapper_world.h"
#include "third_party/blink/renderer/platform/bindings/script_state.h"
#include "third_party/blink/renderer/platform/weborigin/firefox_add_ons.h"
#include "third_party/blink/renderer/platform/weborigin/security_origin.h"
#include "ui/gfx/geometry/rect.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"

namespace blink {

namespace {

gfx::PointF ScrollMax(const LocalDOMWindow* window) {
  LocalFrame* frame = window ? window->GetFrame() : nullptr;
  if (!frame || !frame->View()) {
    return gfx::PointF();
  }
  window->document()->UpdateStyleAndLayout(DocumentUpdateReason::kJavaScript);
  const ScrollOffset max = frame->View()->LayoutViewport()->MaximumScrollOffset();
  return gfx::PointF(
      AdjustForAbsoluteZoom::AdjustScroll(max.x(), frame->LayoutZoomFactor()),
      AdjustForAbsoluteZoom::AdjustScroll(max.y(), frame->LayoutZoomFactor()));
}

bool IsFirefoxAddOnOrigin(const SecurityOrigin& origin) {
  return origin.Protocol() == "chrome-extension" &&
         IsFirefoxAddOn(origin.Host());
}

}  // namespace

std::optional<gfx::PointF> FirefoxScrollMax(v8::Local<v8::Value> value) {
  Element* element =
      V8Element::ToWrappable(v8::Isolate::GetCurrent(), value);
  if (!element) {
    return std::nullopt;
  }
  if (!element->InActiveDocument()) {
    return gfx::PointF();
  }
  Document& document = element->GetDocument();
  document.UpdateStyleAndLayoutForNode(element,
                                       DocumentUpdateReason::kJavaScript);
  if (document.ScrollingElementNoLayout() == element) {
    return ScrollMax(document.domWindow());
  }
  LayoutBox* box = element->GetLayoutBoxForScrolling();
  PaintLayerScrollableArea* area = box ? box->GetScrollableArea() : nullptr;
  if (!area) {
    return gfx::PointF();
  }
  const ScrollOffset max = area->MaximumScrollOffset();
  return gfx::PointF(AdjustForAbsoluteZoom::AdjustScroll(max.x(), *box),
                     AdjustForAbsoluteZoom::AdjustScroll(max.y(), *box));
}

gfx::PointF FirefoxWindowScrollMax(v8::Local<v8::Context> context) {
  return ScrollMax(ToLocalDOMWindow(context));
}

gfx::PointF FirefoxInnerScreen(v8::Local<v8::Context> context) {
  const LocalDOMWindow* window = ToLocalDOMWindow(context);
  LocalFrame* frame = window ? window->GetFrame() : nullptr;
  // As in Blink's window.screenX, the page's zoom doesn't count.
  return frame && frame->View()
             ? gfx::PointF(frame->View()->FrameToScreen(gfx::Rect()).origin())
             : gfx::PointF();
}

v8::Local<v8::Value> FirefoxOriginalTarget(v8::Local<v8::Context> context,
                                           v8::Local<v8::Value> value) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  const Event* event = V8Event::ToWrappable(isolate, value);
  if (!event) {
    return v8::Local<v8::Value>();
  }
  EventTarget* target = event->RawTarget();
  if (event->HasEventPath() && !event->GetEventPath().IsEmpty()) {
    Node* node = &event->GetEventPath()[0].GetNode();
    // The browser's own parts of an element, such as a video's buttons, stay
    // hidden.
    for (ShadowRoot* root = node->ContainingShadowRoot();
         root && root->IsUserAgent(); root = node->ContainingShadowRoot()) {
      node = &root->host();
    }
    target = node;
  }
  ScriptState* state = ScriptState::From(isolate, context);
  return ToV8Traits<IDLNullable<EventTarget>>::ToV8(state, target);
}

bool IsFirefoxAddOnScript(const ScriptState& script_state) {
  const ExecutionContext* context = ExecutionContext::From(&script_state);
  const DOMWrapperWorld& world = script_state.World();
  const scoped_refptr<const SecurityOrigin> origin =
      world.IsIsolatedWorld()
          ? world.IsolatedWorldSecurityOrigin(context->GetAgentClusterID())
          : context->GetSecurityOrigin();
  return origin && IsFirefoxAddOnOrigin(*origin);
}

bool IsFirefoxAddOnPage(const ExecutionContext* context) {
  return context && IsFirefoxAddOnOrigin(*context->GetSecurityOrigin());
}

bool IsFirefoxAnonymousRequest(ScriptState* script_state,
                               const ScriptValue& options) {
  if (options.IsEmpty() || !options.V8Value()->IsObject()) {
    return false;
  }
  if (!IsFirefoxAddOnScript(*script_state)) {
    return false;
  }
  v8::Isolate* isolate = script_state->GetIsolate();
  v8::TryCatch try_catch(isolate);
  for (const char* name : {"mozAnon", "mozSystem"}) {
    v8::Local<v8::Value> value;
    if (options.V8Value()
            .As<v8::Object>()
            ->Get(script_state->GetContext(), V8AtomicString(isolate, name))
            .ToLocal(&value) &&
        value->BooleanValue(isolate)) {
      return true;
    }
  }
  return false;
}

}  // namespace blink
