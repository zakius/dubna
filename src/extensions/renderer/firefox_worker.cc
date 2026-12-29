// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/firefox_worker.h"

#include <string>

#include "base/memory/scoped_refptr.h"
#include "extensions/common/constants.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/renderer/renderer_extension_registry.h"
#include "gin/converter.h"
#include "url/gurl.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-microtask-queue.h"
#include "v8/include/v8-object.h"

namespace extensions {

scoped_refptr<const Extension> FirefoxAddOnOfWorker(
    v8::Local<v8::Context> context) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Context::Scope context_scope(context);
  v8::MicrotasksScope microtasks_scope(
      context, v8::MicrotasksScope::kDoNotRunMicrotasks);
  // No script has run yet, so `origin` is Blink's own: the add-on's for a
  // worker of its page, also one from a blob: URL. A worklet has none. It has
  // the add-on's own scheme once SetFirefoxWorkerNavigator() ran.
  v8::Local<v8::Value> origin;
  if (!context->Global()
           ->Get(context, gin::StringToSymbol(isolate, "origin"))
           .ToLocal(&origin) ||
      !origin->IsString()) {
    return nullptr;
  }
  std::string text = gin::V8ToString(isolate, origin);
  if (text.starts_with("moz-extension:")) {
    text.replace(0, 3, "chrome");
  }
  const GURL url(text);
  if (!url.SchemeIs(kExtensionScheme)) {
    return nullptr;
  }
  scoped_refptr<const Extension> extension =
      RendererExtensionRegistry::Get()->GetRefCountedExtensionOrAppByURL(url);
  return extension && IsFirefoxAddOn(*extension) ? extension : nullptr;
}

bool IsFirefoxAddOnWorker(v8::Local<v8::Context> context) {
  return !!FirefoxAddOnOfWorker(context);
}

}  // namespace extensions
