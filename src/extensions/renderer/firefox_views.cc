// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/firefox_views.h"

#include <algorithm>

#include "extensions/renderer/extension_frame_helper.h"
#include "extensions/renderer/get_script_context.h"
#include "extensions/renderer/script_context.h"

namespace extensions {

int NextFirefoxViewOrder() {
  static int order = 0;
  return ++order;
}

bool IsFirefoxPrivatePage(v8::Local<v8::Context> context) {
  const ScriptContext* const script_context =
      GetScriptContextFromV8Context(context);
  content::RenderFrame* const frame =
      script_context ? script_context->GetRenderFrame() : nullptr;
  return frame && ExtensionFrameHelper::Get(frame)->is_firefox_private_page();
}

void ArrangeFirefoxViews(v8::Local<v8::Context> context,
                         std::vector<content::RenderFrame*>& views) {
  if (!firefox_schema_view::IsFirefoxContext(context)) {
    return;
  }
  const bool is_private = IsFirefoxPrivatePage(context);
  std::erase_if(views, [is_private](content::RenderFrame* view) {
    return ExtensionFrameHelper::Get(view)->is_firefox_private_page() !=
           is_private;
  });
  std::ranges::sort(views, {}, [](content::RenderFrame* view) {
    return ExtensionFrameHelper::Get(view)->firefox_view_order();
  });
}

}  // namespace extensions
