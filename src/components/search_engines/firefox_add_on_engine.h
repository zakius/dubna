// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef COMPONENTS_SEARCH_ENGINES_FIREFOX_ADD_ON_ENGINE_H_
#define COMPONENTS_SEARCH_ENGINES_FIREFOX_ADD_ON_ENGINE_H_

#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "base/strings/string_util.h"

// Firefox add-ons (dubna's webextensions/README.md): the search engine that a
// Firefox add-on brings (firefox_search_engines.h) is an ordinary engine, so
// the user can make it the default and it stays so after a restart. Its GUID
// names the add-on. No other engine has such a GUID.

inline constexpr std::string_view kFirefoxAddOnEngineGuidPrefix =
    "firefox-add-on-";

inline std::string FirefoxAddOnEngineGuid(std::string_view extension_id) {
  return base::StrCat({kFirefoxAddOnEngineGuidPrefix, extension_id});
}

// The ID of the add-on that brings the engine `sync_guid`, empty for any other
// engine.
inline std::string_view AddOnOfFirefoxEngine(std::string_view sync_guid) {
  return base::RemovePrefix(sync_guid, kFirefoxAddOnEngineGuidPrefix)
      .value_or(std::string_view());
}

#endif  // COMPONENTS_SEARCH_ENGINES_FIREFOX_ADD_ON_ENGINE_H_
