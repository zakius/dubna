// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_BINDINGS_FIREFOX_REFUSED_CALL_H_
#define EXTENSIONS_RENDERER_BINDINGS_FIREFOX_REFUSED_CALL_H_

#include <string>

#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace gin {
class Arguments;
}

namespace extensions {

class APIRequestHandler;
class APISignature;

// Firefox add-ons (dubna's webextensions/README.md): answers `call`, an API
// call with `arguments` that the bindings refuse before the browser sees it,
// with `error`: as a rejected promise or runtime.lastError, as the browser's
// own errors are, where Chromium's bindings throw.
void RefuseFirefoxCall(v8::Local<v8::Context> context,
                       const APISignature& signature,
                       const v8::LocalVector<v8::Value>& arguments,
                       std::string error,
                       APIRequestHandler& request_handler,
                       gin::Arguments& call);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_BINDINGS_FIREFOX_REFUSED_CALL_H_
