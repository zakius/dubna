// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_FIREFOX_WORKER_H_
#define EXTENSIONS_RENDERER_FIREFOX_WORKER_H_

#include "v8/include/v8-forward.h"

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): whether `context`, a new
// worker's on the worker's own thread, is a Firefox add-on's. Chromium has no
// ScriptContext for a dedicated or shared worker. No script may have run in it.
bool IsFirefoxAddOnWorker(v8::Local<v8::Context> context);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_FIREFOX_WORKER_H_
