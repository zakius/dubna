// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_COMMON_FIREFOX_NATIVE_APPLICATION_H_
#define EXTENSIONS_COMMON_FIREFOX_NATIVE_APPLICATION_H_

#include <string>
#include <string_view>

namespace extensions {

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): whether `name` is a native
// application's name to Firefox: ^\w+(\.\w+)*$. Unlike Chromium's it may have
// capital letters.
bool IsFirefoxNativeApplicationName(std::string_view name);

// The error that runtime.connectNative() and sendNativeMessage() throw when
// `extension`, a Firefox add-on, gives a `name` that isn't one. Empty when it
// is, and for every other extension, whose port closes with an error instead.
std::string FirefoxNativeApplicationError(const Extension* extension,
                                          std::string_view name);

}  // namespace extensions

#endif  // EXTENSIONS_COMMON_FIREFOX_NATIVE_APPLICATION_H_
