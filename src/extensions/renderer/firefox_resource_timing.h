// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_FIREFOX_RESOURCE_TIMING_H_
#define EXTENSIONS_RENDERER_FIREFOX_RESOURCE_TIMING_H_

namespace extensions {

class ScriptContext;

// Firefox add-ons (dubna's webextensions/README.md): lets the scripts of
// `script_context`, if it is a Firefox add-on's, read the details in a page's
// resource timing of the hosts that the add-on has access to
// (web_firefox_resource_timing.h).
void AddFirefoxResourceTiming(const ScriptContext* script_context);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_FIREFOX_RESOURCE_TIMING_H_
