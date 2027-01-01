// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/firefox_resource_timing.h"

#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/mojom/context_type.mojom.h"
#include "extensions/common/permissions/permission_set.h"
#include "extensions/common/permissions/permissions_data.h"
#include "extensions/renderer/get_script_context.h"
#include "extensions/renderer/script_context.h"
#include "third_party/blink/public/platform/web_firefox_resource_timing.h"
#include "url/gurl.h"

namespace extensions {

namespace {

bool IsFirefoxContext(const ScriptContext* script_context) {
  const Extension* extension =
      script_context ? script_context->extension() : nullptr;
  return extension && IsFirefoxAddOn(*extension) &&
         script_context->context_type() != mojom::ContextType::kUserScript;
}

// Asked at each read, since the user can take the permission back.
bool MayRead(v8::Local<v8::Context> context, const blink::WebURL& url) {
  const ScriptContext* script_context = GetScriptContextFromV8Context(context);
  return IsFirefoxContext(script_context) &&
         script_context->extension()
             ->permissions_data()
             ->active_permissions()
             .HasExplicitAccessToOrigin(GURL(url));
}

}  // namespace

void AddFirefoxResourceTiming(const ScriptContext* script_context) {
  if (IsFirefoxContext(script_context)) {
    blink::SetFirefoxResourceTimingReader(&MayRead);
  }
}

}  // namespace extensions
