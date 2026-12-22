// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_BINDINGS_FIREFOX_COMMAND_SHORTCUTS_H_
#define EXTENSIONS_RENDERER_BINDINGS_FIREFOX_COMMAND_SHORTCUTS_H_

#include <string>
#include <string_view>

#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): Firefox's schema checks
// the shortcut that commands.update() takes, so the call throws for one that
// is no shortcut. The text of that error, for a Firefox add-on's call of
// `method` with `arguments` in `context`, or empty for any other call.
std::string FirefoxCommandShortcutError(
    v8::Local<v8::Context> context,
    std::string_view method,
    const v8::LocalVector<v8::Value>& arguments);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_BINDINGS_FIREFOX_COMMAND_SHORTCUTS_H_
