// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/firefox_draw_window.h"

#include <algorithm>
#include <cstdint>
#include <string_view>
#include <utility>

#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/mojom/context_type.mojom.h"
#include "extensions/common/permissions/permission_set.h"
#include "extensions/common/permissions/permissions_data.h"
#include "extensions/common/url_pattern.h"
#include "extensions/renderer/get_script_context.h"
#include "extensions/renderer/script_context.h"
#include "gin/converter.h"
#include "third_party/blink/public/web/modules/canvas/web_firefox_draw_window.h"
#include "third_party/blink/public/web/web_firefox_canvas.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-function-callback.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-microtask-queue.h"
#include "v8/include/v8-object.h"

namespace extensions {

namespace {

// Gecko's flags. Only the view's changes the picture here.
constexpr std::pair<std::string_view, uint32_t> kFlags[] = {
    {"DRAWWINDOW_DRAW_CARET", 0x01},
    {"DRAWWINDOW_DO_NOT_FLUSH", 0x02},
    {"DRAWWINDOW_DRAW_VIEW", blink::kFirefoxDrawWindowView},
    {"DRAWWINDOW_USE_WIDGET_LAYERS", 0x08},
    {"DRAWWINDOW_ASYNC_DECODE_IMAGES", 0x10},
};

bool IsFirefoxAddOnForAllSites(const ScriptContext* script_context) {
  const Extension* extension =
      script_context ? script_context->extension() : nullptr;
  return extension && IsFirefoxAddOn(*extension) &&
         script_context->context_type() != mojom::ContextType::kUserScript &&
         std::ranges::any_of(extension->permissions_data()
                                 ->active_permissions()
                                 .explicit_hosts(),
                             &URLPattern::match_all_urls);
}

// Asked at each read, since the user can take the permission back.
bool MayReadCanvas(v8::Local<v8::Context> context) {
  return IsFirefoxAddOnForAllSites(GetScriptContextFromV8Context(context));
}

void DrawWindow(const v8::FunctionCallbackInfo<v8::Value>& info) {
  v8::Isolate* isolate = info.GetIsolate();
  if (!MayReadCanvas(isolate->GetCurrentContext())) {
    isolate->ThrowException(v8::Exception::Error(
        gin::StringToV8(isolate, "drawWindow() needs <all_urls>")));
    return;
  }
  blink::FirefoxDrawWindow(info);
}

}  // namespace

void AddFirefoxDrawWindow(ScriptContext* script_context) {
  if (!IsFirefoxAddOnForAllSites(script_context)) {
    return;
  }
  blink::SetFirefoxCanvasReader(&MayReadCanvas);

  v8::Isolate* isolate = script_context->isolate();
  v8::Local<v8::Context> context = script_context->v8_context();
  v8::Context::Scope context_scope(context);
  v8::MicrotasksScope microtasks_scope(
      context, v8::MicrotasksScope::kDoNotRunMicrotasks);
  v8::Local<v8::Value> canvas;
  v8::Local<v8::Value> prototype;
  v8::Local<v8::Function> draw_window;
  // No script has run in `context` yet.
  if (!context->Global()
           ->Get(context,
                 gin::StringToSymbol(isolate, "CanvasRenderingContext2D"))
           .ToLocal(&canvas) ||
      !canvas->IsObject() ||
      !canvas.As<v8::Object>()
           ->Get(context, gin::StringToSymbol(isolate, "prototype"))
           .ToLocal(&prototype) ||
      !prototype->IsObject() ||
      !v8::Function::New(context, &DrawWindow, v8::Local<v8::Value>(), 6,
                         v8::ConstructorBehavior::kThrow)
           .ToLocal(&draw_window)) {
    return;
  }
  draw_window->SetName(gin::StringToSymbol(isolate, "drawWindow"));
  prototype.As<v8::Object>()
      ->CreateDataProperty(context, gin::StringToSymbol(isolate, "drawWindow"),
                           draw_window)
      .Check();
  for (const auto& [name, value] : kFlags) {
    for (v8::Local<v8::Value> object : {canvas, prototype}) {
      object.As<v8::Object>()
          ->CreateDataProperty(context, gin::StringToSymbol(isolate, name),
                               v8::Integer::NewFromUnsigned(isolate, value))
          .Check();
    }
  }
}

}  // namespace extensions
