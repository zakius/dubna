// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_COMMON_FIREFOX_CSS_ORIGIN_H_
#define EXTENSIONS_COMMON_FIREFOX_CSS_ORIGIN_H_

#include <stddef.h>

namespace extensions {

namespace api::extension_types {
enum class CSSOrigin;
}

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): css_origin of the entry
// `index` of `extension`'s content_scripts manifest key, which Chromium's type
// of that key doesn't have: "user" or "author", the default. kNone for any
// other extension.
api::extension_types::CSSOrigin FirefoxContentScriptCssOrigin(
    const Extension& extension,
    size_t index);

}  // namespace extensions

#endif  // EXTENSIONS_COMMON_FIREFOX_CSS_ORIGIN_H_
