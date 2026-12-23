// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_COMMON_FIREFOX_COOKIE_STORE_H_
#define EXTENSIONS_COMMON_FIREFOX_COOKIE_STORE_H_

#include <stddef.h>
#include <stdint.h>

#include <array>
#include <string>
#include <string_view>

#include "base/hash/hash.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): Firefox's cookieStoreId,
// the cookie store a tab's pages use. The default and the private store are
// Chromium's cookie stores "0" and "1". A container's is this prefix and a
// number (FirefoxContainerStoreId()).
inline constexpr char kFirefoxDefaultCookieStore[] = "firefox-default";
inline constexpr char kFirefoxPrivateCookieStore[] = "firefox-private";
inline constexpr char kFirefoxContainerPrefix[] = "firefox-container-";

// The cookieStoreId of the container `container_id`
// (//chrome/browser/containers), whose id is a name or a UUID. Firefox's
// containers have numbers, and add-ons count on it: Multi-Account Containers
// reads the end of a cookieStoreId with Number(). So the containers a profile
// starts with have Firefox's numbers, 1 to 4, and another one a hash of its id,
// which stays the same after a restart, as add-ons store it.
inline std::string FirefoxContainerStoreId(std::string_view container_id) {
  constexpr auto kFirst = std::to_array<std::string_view>(
      {"personal", "work", "banking", "shopping"});
  uint32_t number = base::PersistentHash(container_id);
  for (size_t i = 0; i < kFirst.size(); ++i) {
    if (container_id == kFirst[i]) {
      number = static_cast<uint32_t>(i + 1);
    }
  }
  return base::StrCat({kFirefoxContainerPrefix, base::NumberToString(number)});
}

}  // namespace extensions

#endif  // EXTENSIONS_COMMON_FIREFOX_COOKIE_STORE_H_
