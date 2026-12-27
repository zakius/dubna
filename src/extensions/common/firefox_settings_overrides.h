// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_COMMON_FIREFOX_SETTINGS_OVERRIDES_H_
#define EXTENSIONS_COMMON_FIREFOX_SETTINGS_OVERRIDES_H_

#include <optional>
#include <string_view>

#include "base/values.h"
#include "url/gurl.h"

namespace extensions {

class Extension;
class Manifest;

// Firefox add-ons (dubna's webextensions/README.md): the home page of a Firefox
// add-on, chrome_settings_overrides.homepage.

// Chromium reads chrome_settings_overrides only on Windows and macOS. Firefox
// reads it on Linux too, so this puts a Firefox add-on's back into `available`,
// the values of `manifest` that this platform has.
void KeepFirefoxSettingsOverrides(const Manifest& manifest,
                                  base::DictValue& available);

// The home page that `homepage` of `add_on`, a Firefox add-on, means: a web
// page, or on desktop a page of the add-on by its path, as new tab add-ons have
// it ("index.html"). None for any other URL. Firefox separates several home
// pages with "|" and lets an add-on set only one, so a "|" is part of its URL.
std::optional<GURL> FirefoxHomePage(const Extension& add_on,
                                    std::string_view homepage);

}  // namespace extensions

#endif  // EXTENSIONS_COMMON_FIREFOX_SETTINGS_OVERRIDES_H_
