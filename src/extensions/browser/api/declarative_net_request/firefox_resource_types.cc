// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/api/declarative_net_request/firefox_resource_types.h"

#include <algorithm>
#include <iterator>
#include <vector>

#include "base/check.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "components/url_pattern_index/url_pattern_index.h"
#include "extensions/browser/api/declarative_net_request/utils.h"

namespace extensions::declarative_net_request {

namespace dnr_api = api::declarative_net_request;
namespace flat_rule = url_pattern_index::flat;

namespace {

struct FirefoxType {
  dnr_api::ResourceType type;
  flat_rule::ElementType element_type;
  WebRequestResourceType chromium_type;
};

// OBJECT_SUBREQUEST, which no request in Chromium has, stands for the types
// that webRequest gives no request here. WEBBUNDLE stands for "json", as in
// firefox_request_details.h.
constexpr FirefoxType kFirefoxTypes[] = {
    {dnr_api::ResourceType::kBeacon, flat_rule::ElementType_PING,
     WebRequestResourceType::PING},
    {dnr_api::ResourceType::kImageset, flat_rule::ElementType_IMAGE,
     WebRequestResourceType::IMAGE},
    {dnr_api::ResourceType::kJson, flat_rule::ElementType_WEBBUNDLE,
     WebRequestResourceType::SCRIPT},
    {dnr_api::ResourceType::kObjectSubrequest,
     flat_rule::ElementType_OBJECT_SUBREQUEST, WebRequestResourceType::OBJECT},
    {dnr_api::ResourceType::kSpeculative,
     flat_rule::ElementType_OBJECT_SUBREQUEST, WebRequestResourceType::OTHER},
    {dnr_api::ResourceType::kWebManifest,
     flat_rule::ElementType_OBJECT_SUBREQUEST, WebRequestResourceType::OTHER},
    {dnr_api::ResourceType::kXmlDtd, flat_rule::ElementType_OBJECT_SUBREQUEST,
     WebRequestResourceType::OTHER},
    {dnr_api::ResourceType::kXslt, flat_rule::ElementType_OBJECT_SUBREQUEST,
     WebRequestResourceType::STYLESHEET},
};

// Null for a type that Chromium has too.
const FirefoxType* Find(dnr_api::ResourceType type) {
  auto it = std::ranges::find(kFirefoxTypes, type, &FirefoxType::type);
  return it == std::end(kFirefoxTypes) ? nullptr : &*it;
}

uint16_t GetMask(const std::vector<dnr_api::ResourceType>& types) {
  uint16_t mask = flat_rule::ElementType_NONE;
  for (dnr_api::ResourceType type : types) {
    mask |= GetElementType(type);
  }
  return mask;
}

bool IsFrame(dnr_api::ResourceType type) {
  return type == dnr_api::ResourceType::kMainFrame ||
         type == dnr_api::ResourceType::kSubFrame;
}

}  // namespace

flat_rule::ElementType FirefoxElementType(dnr_api::ResourceType type) {
  const FirefoxType* firefox_type = Find(type);
  CHECK(firefox_type);
  return firefox_type->element_type;
}

WebRequestResourceType ChromiumTypeOf(dnr_api::ResourceType type) {
  const FirefoxType* firefox_type = Find(type);
  CHECK(firefox_type);
  return firefox_type->chromium_type;
}

ParseResult ComputeFirefoxElementTypes(const dnr_api::Rule& rule,
                                       uint16_t* element_types) {
  const auto& included = rule.condition.resource_types;
  const auto& excluded = rule.condition.excluded_resource_types;
  // By name: a rule for "image" may exclude "imageset", which has the same bit.
  if (included && excluded &&
      std::ranges::find_first_of(*included, *excluded) != included->end()) {
    return ParseResult::ERROR_RESOURCE_TYPE_DUPLICATED;
  }
  if (rule.action.type == dnr_api::RuleActionType::kAllowAllRequests &&
      (!included || !std::ranges::all_of(*included, IsFrame))) {
    return ParseResult::ERROR_INVALID_ALLOW_ALL_REQUESTS_RESOURCE_TYPE;
  }

  if (included) {
    *element_types = GetMask(*included);
  } else if (excluded) {
    // Also for an empty list, which excludes not even main_frame. A rule that
    // excludes every type is valid and matches nothing.
    *element_types = flat_rule::ElementType_ANY & ~GetMask(*excluded);
  } else {
    *element_types = url_pattern_index::kDefaultFlatElementTypesMask;
  }
  return ParseResult::SUCCESS;
}

void KeepChromiumTypes(base::expected<dnr_api::Rule, std::u16string>& rule) {
  if (rule.has_value()) {
    for (const auto* types : {&rule->condition.resource_types,
                              &rule->condition.excluded_resource_types}) {
      if (!*types) {
        continue;
      }
      auto it = std::ranges::find_if(**types, &Find);
      if (it != (*types)->end()) {
        // The parser's text for a value that isn't in an enum.
        rule = base::unexpected(base::StrCat(
            {u"'ResourceType': ",
             dnr_api::GetResourceTypeParseError(dnr_api::ToString(*it))}));
        break;
      }
    }
  }
  if (rule.has_value()) {
    return;
  }
  for (const FirefoxType& type : kFirefoxTypes) {
    base::ReplaceFirstSubstringAfterOffset(
        &rule.error(), 0,
        base::StrCat({u" or \"",
                      base::ASCIIToUTF16(dnr_api::ToString(type.type)), u"\""}),
        u"");
  }
}

}  // namespace extensions::declarative_net_request
