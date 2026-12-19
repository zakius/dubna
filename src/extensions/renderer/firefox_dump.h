// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_FIREFOX_DUMP_H_
#define EXTENSIONS_RENDERER_FIREFOX_DUMP_H_

#include "v8/include/v8-forward.h"

namespace extensions {

class ScriptContext;

// Firefox add-ons (dubna's webextensions/README.md): Gecko gives every global
// dump(message), which writes the message to the terminal when the pref
// browser.dom.window.dump.enabled is on. A release Firefox has it off, so
// add-ons leave the calls in, and without the function such a call stops the
// add-on's script. Here the message is a verbose log line, which a developer
// turns on with --enable-logging=stderr --vmodule=firefox_dump=1. Only a
// Firefox add-on's contexts get the function, never a web page's.

// Adds dump() to `script_context`, a page, background service worker, content
// script or user script, if it is a Firefox add-on's.
void AddFirefoxDump(ScriptContext* script_context);

// Adds dump() to `context`, a new worker's on the worker's own thread, if the
// worker is a Firefox add-on's. Chromium has no ScriptContext for a dedicated
// or shared worker.
void AddFirefoxWorkerDump(v8::Local<v8::Context> context);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_FIREFOX_DUMP_H_
