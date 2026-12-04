// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_BINDINGS_FIREFOX_ARGUMENT_ERRORS_H_
#define EXTENSIONS_RENDERER_BINDINGS_FIREFOX_ARGUMENT_ERRORS_H_

#include <optional>
#include <string>

#include "v8/include/v8-forward.h"

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): an integer argument or
// property outside its schema's minimum or maximum, which ArgumentSpec
// refuses with Chromium's "Value must be at least -2.". In a Firefox add-on's
// context (firefox_schema_view.h's IsFirefoxContext()) `error` becomes
// Firefox's text (Schemas.sys.mjs), "Integer -3 is too small (must be at
// least -2)" or "Integer 9 is too big (must be at most 8)", which add-ons and
// Firefox's tests compare. The bindings still name the argument around it.
void SetFirefoxIntegerBoundsError(v8::Local<v8::Context> context,
                                  int value,
                                  const std::optional<int>& minimum,
                                  const std::optional<int>& maximum,
                                  std::string* error);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_BINDINGS_FIREFOX_ARGUMENT_ERRORS_H_
