// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_FIREFOX_RUNNING_SCRIPT_H_
#define EXTENSIONS_RENDERER_FIREFOX_RUNNING_SCRIPT_H_

namespace mojo {
class BinderMap;
}  // namespace mojo

namespace extensions {

// Firefox add-ons (dubna): lets the browser ask which content script the main
// thread runs (firefox_running_script.mojom). Called on the main thread.
void ExposeFirefoxRunningScript(mojo::BinderMap& binders);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_FIREFOX_RUNNING_SCRIPT_H_
