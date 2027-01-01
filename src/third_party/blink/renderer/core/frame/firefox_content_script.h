// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_FIREFOX_CONTENT_SCRIPT_H_
#define THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_FIREFOX_CONTENT_SCRIPT_H_

#include "third_party/blink/renderer/core/core_export.h"
#include "third_party/blink/renderer/platform/bindings/v8_binding.h"

namespace blink {

class ScriptState;
enum class ExecuteScriptPolicy;
struct WebScriptSource;

// Whether `script_state` is a Firefox add-on's content script's, in its isolated
// world.
CORE_EXPORT bool IsFirefoxContentScript(const ScriptState& script_state);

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

// Runs the scripts of a Firefox add-on's scripting.executeScript(), in any
// world, or the one of its tabs.executeScript(), and returns what the call's
// result for the frame is made of, as one object, or a promise for it:
//
// - {result: <value>}, the last script's result, awaited if it's a promise.
//   Without `result` if that is undefined. An object is its structured clone,
//   so that a Map or a Date arrives as one, in storage's format
//   (extensions/common/firefox_storage_clone.h), and the add-on's renderer
//   reads it (firefox_scripting_results.h).
// - {error: {clone: "<base64>", message: "<message>"}}, what a script threw, or
//   what the last one's promise rejected with: the bytes that
//   v8::ValueSerializer writes, and for an Error its message, which the browser
//   can't read from them. As in Firefox, the scripts after one that threw don't
//   run, and the console doesn't get the error.
// - {error: {name: "<name>", message: "<message>"}}, if that is a DOMException,
//   which V8 alone can't clone.
// - {error: {}}, if that or the result can't be cloned.
//
// Chromium drops what a script throws. This goes to the browser the way a
// result does, and firefox_scripting.h (//extensions/browser/api/scripting) and
// firefox_execute_code.h (//extensions/browser/api) read it there. Empty if the
// scripts removed the frame.
v8::LocalVector<v8::Value> RunFirefoxInjection(
    ScriptState* script_state,
    const Vector<WebScriptSource>& sources,
    ExecuteScriptPolicy policy);

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_FIREFOX_CONTENT_SCRIPT_H_
