// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_API_DECLARATIVE_NET_REQUEST_FIREFOX_RESOURCE_TYPES_H_
#define EXTENSIONS_BROWSER_API_DECLARATIVE_NET_REQUEST_FIREFOX_RESOURCE_TYPES_H_

#include <stdint.h>

#include <string>

#include "base/types/expected.h"
#include "extensions/browser/api/declarative_net_request/constants.h"
#include "extensions/browser/api/declarative_net_request/flat/extension_ruleset_generated.h"
#include "extensions/common/api/declarative_net_request.h"
#include "extensions/common/api/web_request/web_request_resource_type.h"

namespace extensions::declarative_net_request {

// Firefox add-ons (dubna's webextensions/README.md): their rules may name the
// resource types that only Firefox has, such as "json". A rule matches the
// requests that a webRequest listener with the same types gets
// (firefox_web_request.js), by the bits that Chromium's index has.

// The bit in the index for `type`, one that only Firefox has.
url_pattern_index::flat::ElementType FirefoxElementType(
    api::declarative_net_request::ResourceType type);

// What Chromium calls a request of `type`, one that only Firefox has.
WebRequestResourceType ChromiumTypeOf(
    api::declarative_net_request::ResourceType type);

// The bits of the types that `rule`, a Firefox add-on's, matches.
ParseResult ComputeFirefoxElementTypes(
    const api::declarative_net_request::Rule& rule,
    uint16_t* element_types);

// Makes `rule`, a Chrome extension's static one as the generated parser read
// it, an error if it names a type that only Firefox has. The parser takes those
// for every extension, and lists them in its own errors.
void KeepChromiumTypes(
    base::expected<api::declarative_net_request::Rule, std::u16string>& rule);

}  // namespace extensions::declarative_net_request

#endif  // EXTENSIONS_BROWSER_API_DECLARATIVE_NET_REQUEST_FIREFOX_RESOURCE_TYPES_H_
