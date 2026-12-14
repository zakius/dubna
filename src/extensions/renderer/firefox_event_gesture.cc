// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/firefox_event_gesture.h"

#include "content/public/renderer/render_frame.h"
#include "extensions/common/extension.h"
#include "extensions/common/extension_id.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/mojom/event_dispatcher.mojom.h"
#include "extensions/common/utils/extension_utils.h"
#include "extensions/renderer/extension_frame_helper.h"
#include "extensions/renderer/renderer_extension_registry.h"
#include "third_party/blink/public/web/web_local_frame.h"

namespace extensions {

void EndFirefoxEventGesture(const mojom::DispatchEventParams& params,
                            bool listened_in_background_page) {
  // The condition under which Dispatcher::DispatchEvent() gave the
  // activation; a listener in the background page means an extension's host.
  if (!params.is_user_gesture || !listened_in_background_page) {
    return;
  }
  const ExtensionId& extension_id =
      GenerateExtensionIdFromHostId(*params.host_id);
  const Extension* extension =
      RendererExtensionRegistry::Get()->GetByID(extension_id);
  if (!extension || !IsFirefoxAddOn(*extension)) {
    return;
  }
  // Looked up again, as a listener may have closed the page.
  content::RenderFrame* frame =
      ExtensionFrameHelper::GetBackgroundPageFrame(extension_id);
  if (!frame) {
    return;
  }
  frame->GetWebFrame()->ConsumeTransientUserActivation();
}

}  // namespace extensions
