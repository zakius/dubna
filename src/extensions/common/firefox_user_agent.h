// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_COMMON_FIREFOX_USER_AGENT_H_
#define EXTENSIONS_COMMON_FIREFOX_USER_AGENT_H_

#include <string>

#include "build/build_config.h"

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): what Firefox says of
// itself on this platform. addons.mozilla.org gets it
// (firefox_amo_user_agent.h), and an add-on's own pages
// (firefox_navigator.h).

// The user agent, with FirefoxAppVersion() (firefox_version.h) as Firefox's
// version, for example
// "Mozilla/5.0 (X11; Linux x86_64; rv:157.0) Gecko/20100101 Firefox/157.0".
std::string FirefoxUserAgent();

// navigator.appVersion and navigator.oscpu.
#if BUILDFLAG(IS_WIN)
inline constexpr char kFirefoxNavigatorAppVersion[] = "5.0 (Windows)";
inline constexpr char kFirefoxNavigatorOscpu[] = "Windows NT 10.0; Win64; x64";
#elif BUILDFLAG(IS_MAC)
inline constexpr char kFirefoxNavigatorAppVersion[] = "5.0 (Macintosh)";
inline constexpr char kFirefoxNavigatorOscpu[] = "Intel Mac OS X 10.15";
#elif BUILDFLAG(IS_ANDROID)
inline constexpr char kFirefoxNavigatorAppVersion[] = "5.0 (Android 10)";
inline constexpr char kFirefoxNavigatorOscpu[] = "Linux armv81";
#else
inline constexpr char kFirefoxNavigatorAppVersion[] = "5.0 (X11)";
inline constexpr char kFirefoxNavigatorOscpu[] = "Linux x86_64";
#endif

}  // namespace extensions

#endif  // EXTENSIONS_COMMON_FIREFOX_USER_AGENT_H_
