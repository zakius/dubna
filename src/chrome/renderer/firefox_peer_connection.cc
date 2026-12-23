// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/renderer/firefox_peer_connection.h"

#include "base/check.h"
#include "chrome/common/renderer_configuration.mojom.h"
#include "chrome/renderer/chrome_render_thread_observer.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"

FirefoxPeerConnection::FirefoxPeerConnection(
    content::RenderFrame* render_frame,
    const ChromeRenderThreadObserver& thread_observer)
    : content::RenderFrameObserver(render_frame),
      thread_observer_(thread_observer) {}

FirefoxPeerConnection::~FirefoxPeerConnection() = default;

void FirefoxPeerConnection::DidCreateScriptContext(
    v8::Local<v8::Context> context,
    int32_t world_id) {
  if (thread_observer_->GetDynamicParams()->peer_connection_enabled) {
    return;
  }
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::HandleScope handle_scope(isolate);
  v8::Context::Scope context_scope(context);
  for (v8::Local<v8::String> name :
       {v8::String::NewFromUtf8Literal(isolate, "RTCPeerConnection"),
        v8::String::NewFromUtf8Literal(isolate, "webkitRTCPeerConnection")}) {
    // Both are configurable, as every interface object is.
    CHECK(context->Global()->Delete(context, name).FromMaybe(false));
  }
}

void FirefoxPeerConnection::OnDestruct() {
  delete this;
}
