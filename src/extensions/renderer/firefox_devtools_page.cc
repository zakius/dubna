// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/firefox_devtools_page.h"

#include "content/public/common/url_constants.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/mojom/context_type.mojom.h"
#include "extensions/renderer/script_context.h"
#include "third_party/blink/public/platform/web_security_origin.h"
#include "third_party/blink/public/platform/web_string.h"
#include "third_party/blink/public/web/web_frame.h"
#include "third_party/blink/public/web/web_local_frame.h"

namespace extensions {

bool IsFirefoxDevToolsPage(const ScriptContext& script_context) {
  const Extension* extension = script_context.extension();
  if (!extension || !IsFirefoxAddOn(*extension) ||
      script_context.context_type() !=
          mojom::ContextType::kPrivilegedExtension ||
      !script_context.web_frame()) {
    return false;
  }
  // DevTools' own page is the top frame.
  return script_context.web_frame()->Top()->GetSecurityOrigin().Protocol() ==
         content::kChromeDevToolsScheme;
}

}  // namespace extensions
