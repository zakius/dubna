// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_FIREFOX_CONTENT_SCRIPT_H_
#define THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_FIREFOX_CONTENT_SCRIPT_H_

#include "third_party/blink/renderer/platform/bindings/v8_binding.h"

namespace blink {

class ScriptState;
enum class ExecuteScriptPolicy;
struct WebScriptSource;

// Runs one file of a Firefox add-on's content script in its isolated world, and
// returns its result, or an empty handle when it threw.
//
// In Firefox a content script's global is a sandbox with the page's window as
// its prototype, so a script can start with `let top`. Here the global is a
// Window, whose own `window`, `document`, `location` and `top` can't be
// redeclared, and such a script fails before its first statement. This runs it
// again as a block. Its `var`s and plain functions still reach the add-on's
// next files. Its `let`, `const` and `class` names don't, unlike in Firefox.
v8::Local<v8::Value> RunFirefoxContentScript(ScriptState* script_state,
                                             const WebScriptSource& source,
                                             ExecuteScriptPolicy policy);

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_FIREFOX_CONTENT_SCRIPT_H_
