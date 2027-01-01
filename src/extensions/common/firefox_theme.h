// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_COMMON_FIREFOX_THEME_H_
#define EXTENSIONS_COMMON_FIREFOX_THEME_H_

#include <optional>
#include <string>

#include "base/values.h"

namespace extensions {

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): Firefox's static themes.
// The manifest's theme of `extension`, with Firefox's keys and colours; null
// when it isn't a Firefox add-on's theme.
const base::DictValue* GetFirefoxTheme(const Extension& extension);

// The manifest's dark_theme, which Firefox shows in place of the theme while
// the system is dark; null for a theme without one.
const base::DictValue* GetFirefoxDarkTheme(const Extension& extension);

// Why Firefox refuses to install the theme, empty if it doesn't: a theme's
// manifest may only have a theme's keys, no background, permissions or button.
// A theme that is installed already keeps loading.
std::string FirefoxThemeError(const Extension& extension);

// Whether the add-on of `manifest` is a theme that FirefoxThemeError() has
// nothing against, without theme_experiment: one of colours and images alone.
bool IsFirefoxStaticTheme(const base::DictValue& manifest);

// What ThemeHandler reads in place of that theme, null when there is none: the
// frame image alone, which Chromium's theme code then makes safe to decode as
// the theme installs, and keeps for the next start. Chromium's keys take only
// lists of numbers as colours, and have other names for some, so ThemeAPI shows
// the colours, as it does theme.update()'s.
std::optional<base::DictValue> FirefoxThemeForChromium(
    const Extension& extension);

}  // namespace extensions

#endif  // EXTENSIONS_COMMON_FIREFOX_THEME_H_
