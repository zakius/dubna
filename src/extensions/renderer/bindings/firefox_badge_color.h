// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_BINDINGS_FIREFOX_BADGE_COLOR_H_
#define EXTENSIONS_RENDERER_BINDINGS_FIREFOX_BADGE_COLOR_H_

#include <string_view>

#include "base/values.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): the badge of a toolbar
// button takes every CSS colour in Firefox. The browser's own parser, which has
// no style engine, knows hex colours, the plainest rgb() and hsl(), and most
// names, not "transparent".
//
// When `method` ("action.setBadgeTextColor") in `context`, a Firefox add-on's,
// sets one of a badge's colours, this writes a CSS colour in its `arguments` in
// hex. The browser refuses what is no colour.
void WriteFirefoxBadgeColorInHex(v8::Local<v8::Context> context,
                                 std::string_view method,
                                 base::ListValue& arguments);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_BINDINGS_FIREFOX_BADGE_COLOR_H_
