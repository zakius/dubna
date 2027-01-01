// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_FIREFOX_GECKO_MEMBERS_H_
#define THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_FIREFOX_GECKO_MEMBERS_H_

#include "third_party/blink/renderer/core/core_export.h"

namespace blink {

class ExecutionContext;
class ScriptState;
class ScriptValue;

// Whether `script_state` is of a Firefox add-on: of its page or of its content
// script.
CORE_EXPORT bool IsFirefoxAddOnScript(const ScriptState& script_state);

// Whether `context` is of a Firefox add-on's own page.
CORE_EXPORT bool IsFirefoxAddOnPage(const ExecutionContext* context);

// Whether `options`, the argument of a new XMLHttpRequest, asks for a request
// without cookies, as only Gecko lets it: {mozAnon: true} or {mozSystem: true}
// by a script of a Firefox add-on. Other scripts' options aren't read at all.
CORE_EXPORT bool IsFirefoxAnonymousRequest(ScriptState* script_state,
                                           const ScriptValue& options);

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_FIREFOX_GECKO_MEMBERS_H_
