// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/firefox_event_page_idle.h"

#include "content/public/renderer/render_frame.h"
#include "extensions/common/extension.h"
#include "extensions/common/extension_id.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/mojom/frame.mojom.h"
#include "extensions/renderer/bindings/firefox_pending_listeners.h"
#include "extensions/renderer/extension_frame_helper.h"
#include "extensions/renderer/renderer_extension_registry.h"
#include "extensions/renderer/script_context.h"
#include "extensions/renderer/script_context_set.h"
#include "v8/include/v8-local-handle.h"

namespace extensions {

void PutOffFirefoxSuspendForPendingListeners() {
  // The browser doesn't say which add-on it asks about, but an extension
  // process has one extension's pages.
  for (const ExtensionId& id : RendererExtensionRegistry::Get()->GetIDs()) {
    const Extension* extension = RendererExtensionRegistry::Get()->GetByID(id);
    if (!extension || !IsFirefoxAddOn(*extension)) {
      continue;
    }
    content::RenderFrame* frame =
        ExtensionFrameHelper::GetBackgroundPageFrame(id);
    ScriptContext* context =
        frame ? ScriptContextSet::GetMainWorldContextForFrame(frame) : nullptr;
    if (!context || !ExtensionFrameHelper::IsContextForEventPage(context)) {
      continue;
    }
    v8::HandleScope handle_scope(context->isolate());
    if (!TakePendingFirefoxListeners(context->isolate(),
                                     context->v8_context())) {
      continue;
    }
    mojom::LocalFrameHost* host =
        ExtensionFrameHelper::Get(frame)->GetLocalFrameHost();
    host->IncrementLazyKeepaliveCount();
    host->DecrementLazyKeepaliveCount();
  }
}

}  // namespace extensions
