// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_FIREFOX_WORKER_H_
#define EXTENSIONS_RENDERER_FIREFOX_WORKER_H_

#include "base/memory/scoped_refptr.h"
#include "v8/include/v8-forward.h"

namespace extensions {

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): the Firefox add-on whose
// `context` is, a new worker's on the worker's own thread, or null. Chromium
// has no ScriptContext for a dedicated or shared worker. No script may have run
// in it.
scoped_refptr<const Extension> FirefoxAddOnOfWorker(
    v8::Local<v8::Context> context);

// Whether there is one.
bool IsFirefoxAddOnWorker(v8::Local<v8::Context> context);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_FIREFOX_WORKER_H_
