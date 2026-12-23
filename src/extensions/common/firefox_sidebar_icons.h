// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_COMMON_FIREFOX_SIDEBAR_ICONS_H_
#define EXTENSIONS_COMMON_FIREFOX_SIDEBAR_ICONS_H_

#include "extensions/common/icons/extension_icon_set.h"

namespace extensions {

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): the default_icon of a
// Firefox add-on's sidebar_action, which its side panel shows. Empty without
// one, for another extension, and on Android, where Firefox has no sidebar.
// A renderer draws an SVG file (firefox_svg_images.h). A packed install decodes
// the others outside the browser process and saves them again
// (ChromeExtensionsClient::GetBrowserImagePaths()).
ExtensionIconSet GetFirefoxSidebarIcons(const Extension& extension);

}  // namespace extensions

#endif  // EXTENSIONS_COMMON_FIREFOX_SIDEBAR_ICONS_H_
