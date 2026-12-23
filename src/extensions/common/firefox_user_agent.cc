// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/common/firefox_user_agent.h"

#include <string>

#include "base/strings/strcat.h"
#include "build/build_config.h"
#include "extensions/common/firefox_version.h"

namespace extensions {

namespace {

// Firefox's own platform part of its user agent.
constexpr char kFirefoxPlatform[] =
#if BUILDFLAG(IS_WIN)
    "Windows NT 10.0; Win64; x64";
#elif BUILDFLAG(IS_MAC)
    "Macintosh; Intel Mac OS X 10.15";
#elif BUILDFLAG(IS_ANDROID)
    "Android 10; Mobile";
#else
    "X11; Linux x86_64";
#endif

}  // namespace

std::string FirefoxUserAgent() {
  const std::string version = FirefoxAppVersion();
  // Firefox for Android puts its version where the desktop has a fixed date.
  const std::string gecko =
#if BUILDFLAG(IS_ANDROID)
      version;
#else
      "20100101";
#endif
  return base::StrCat({"Mozilla/5.0 (", kFirefoxPlatform, "; rv:", version,
                       ") Gecko/", gecko, " Firefox/", version});
}

}  // namespace extensions
