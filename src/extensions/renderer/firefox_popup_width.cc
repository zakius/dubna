// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/firefox_popup_width.h"

#include "content/public/renderer/render_frame.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/mojom/view_type.mojom.h"
#include "extensions/renderer/extension_frame_helper.h"
#include "third_party/blink/public/web/web_document.h"
#include "third_party/blink/public/web/web_firefox_popup_width.h"
#include "third_party/blink/public/web/web_local_frame.h"
#include "url/gurl.h"

namespace extensions {

void MaybeUseFirefoxPopupWidth(blink::WebLocalFrame* frame,
                               const Extension* extension) {
  // Only a Firefox add-on's popup shows a web page, which has no extension.
  const bool is_firefox_popup =
      extension ? IsFirefoxAddOn(*extension)
                : GURL(frame->GetDocument().Url()).SchemeIsHTTPOrHTTPS();
  if (!is_firefox_popup || frame->Parent()) {
    return;
  }
  content::RenderFrame* render_frame =
      content::RenderFrame::FromWebFrame(frame);
  ExtensionFrameHelper* helper =
      render_frame ? ExtensionFrameHelper::Get(render_frame) : nullptr;
  if (helper && helper->view_type() == mojom::ViewType::kExtensionPopup) {
    blink::UseFirefoxPopupWidth(frame);
  }
}

}  // namespace extensions
