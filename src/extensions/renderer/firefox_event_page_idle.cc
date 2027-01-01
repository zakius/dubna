// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/firefox_event_page_idle.h"

#include "base/supports_user_data.h"
#include "content/public/renderer/render_frame.h"
#include "extensions/common/extension.h"
#include "extensions/common/extension_id.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/mojom/frame.mojom.h"
#include "extensions/renderer/bindings/firefox_pending_listeners.h"
#include "extensions/renderer/bindings/get_per_context_data.h"
#include "extensions/renderer/extension_frame_helper.h"
#include "extensions/renderer/renderer_extension_registry.h"
#include "extensions/renderer/script_context.h"
#include "extensions/renderer/script_context_set.h"
#include "v8/include/v8-local-handle.h"

namespace extensions {

namespace {

struct Suspending : public base::SupportsUserData::Data {
  static constexpr char kPerContextDataKey[] = "firefox_event_page_suspending";

  bool value = false;
};

// The event page's context of `extension_id`, if that is a Firefox add-on.
ScriptContext* GetEventPageContext(const ExtensionId& extension_id) {
  const Extension* extension =
      RendererExtensionRegistry::Get()->GetByID(extension_id);
  content::RenderFrame* frame =
      extension && IsFirefoxAddOn(*extension)
          ? ExtensionFrameHelper::GetBackgroundPageFrame(extension_id)
          : nullptr;
  ScriptContext* context =
      frame ? ScriptContextSet::GetMainWorldContextForFrame(frame) : nullptr;
  return context && ExtensionFrameHelper::IsContextForEventPage(context)
             ? context
             : nullptr;
}

}  // namespace

void PutOffFirefoxSuspendForPendingListeners() {
  // The browser doesn't say which add-on it asks about, but an extension
  // process has one extension's pages.
  for (const ExtensionId& id : RendererExtensionRegistry::Get()->GetIDs()) {
    ScriptContext* context = GetEventPageContext(id);
    if (!context) {
      continue;
    }
    v8::HandleScope handle_scope(context->isolate());
    if (!TakePendingFirefoxListeners(context->isolate(),
                                     context->v8_context())) {
      continue;
    }
    mojom::LocalFrameHost* host =
        ExtensionFrameHelper::Get(context->GetRenderFrame())
            ->GetLocalFrameHost();
    host->IncrementLazyKeepaliveCount();
    host->DecrementLazyKeepaliveCount();
  }
}

void SetFirefoxEventPageSuspending(const ExtensionId& extension_id,
                                   bool suspending) {
  ScriptContext* context = GetEventPageContext(extension_id);
  if (!context) {
    return;
  }
  v8::HandleScope handle_scope(context->isolate());
  if (Suspending* data = GetPerContextData<Suspending>(
          context->v8_context(), CreatePerContextData::kCreateIfMissing)) {
    data->value = suspending;
  }
}

bool IsFirefoxEventPageSuspending(v8::Local<v8::Context> context) {
  const Suspending* data = GetPerContextData<Suspending>(
      context, CreatePerContextData::kDontCreateIfMissing);
  return data && data->value;
}

}  // namespace extensions
