// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_FIREFOX_URLS_H_
#define EXTENSIONS_RENDERER_FIREFOX_URLS_H_

#include <string>
#include <string_view>

#include "base/values.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace extensions {
class ScriptContext;

// Only for forwarding errors to Chromium's extension error console.
std::u16string FirefoxConsoleSource(const std::u16string& source);
std::string FirefoxSenderURL(const ScriptContext& context, std::string url);
void ResolveFirefoxURLs(const ScriptContext& context,
                        std::string_view method,
                        base::ListValue& args);
void ShowFirefoxURLs(v8::Local<v8::Context> context,
                     std::string_view name,
                     const v8::LocalVector<v8::Value>& values);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_FIREFOX_URLS_H_
