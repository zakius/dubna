// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/api/declarative_net_request/firefox_resource_types.h"

#include <algorithm>
#include <iterator>
#include <optional>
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

// Chromium's index has a bit left for only one of these, WEBBUNDLE's: Firefox
// has no web bundles, and calls a request for one "other". So that bit stands
// for them all, and FirefoxTypeBit() tells them apart. "imageset" is an image,
// as the renderer doesn't tell the browser which images come from a set.
//
// An indexed ruleset keeps the positions in this list, so another order needs a
// new kIndexedRulesetFormatVersion.
constexpr FirefoxType kFirefoxTypes[] = {
    {dnr_api::ResourceType::kBeacon, flat_rule::ElementType_WEBBUNDLE,
     WebRequestResourceType::PING},
    {dnr_api::ResourceType::kImageset, flat_rule::ElementType_IMAGE,
     WebRequestResourceType::IMAGE},
    {dnr_api::ResourceType::kJson, flat_rule::ElementType_WEBBUNDLE,
     WebRequestResourceType::SCRIPT},
    {dnr_api::ResourceType::kObjectSubrequest, flat_rule::ElementType_WEBBUNDLE,
     WebRequestResourceType::OBJECT},
    {dnr_api::ResourceType::kSpeculative, flat_rule::ElementType_WEBBUNDLE,
     WebRequestResourceType::OTHER},
    {dnr_api::ResourceType::kWebManifest, flat_rule::ElementType_WEBBUNDLE,
     WebRequestResourceType::OTHER},
    {dnr_api::ResourceType::kXmlDtd, flat_rule::ElementType_WEBBUNDLE,
     WebRequestResourceType::OTHER},
    {dnr_api::ResourceType::kXslt, flat_rule::ElementType_WEBBUNDLE,
     WebRequestResourceType::STYLESHEET},
};

// Null for a type that Chromium has too.
const FirefoxType* Find(dnr_api::ResourceType type) {
  auto it = std::ranges::find(kFirefoxTypes, type, &FirefoxType::type);
  return it == std::end(kFirefoxTypes) ? nullptr : &*it;
}

// The types of a rule: those with a bit in the index, and the others.
struct TypeBits {
  uint16_t element_types = flat_rule::ElementType_NONE;
  uint16_t firefox_types = 0;
};

TypeBits GetBits(const std::vector<dnr_api::ResourceType>& types) {
  TypeBits bits;
  for (dnr_api::ResourceType type : types) {
    bits.element_types |= GetElementType(type);
    bits.firefox_types |= FirefoxTypeBit(type);
  }
  return bits;
}

// Every type that WEBBUNDLE stands for.
uint16_t AllFirefoxTypes() {
  uint16_t all = 0;
  for (const FirefoxType& type : kFirefoxTypes) {
    all |= FirefoxTypeBit(type.type);
  }
  return all;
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

uint16_t FirefoxTypeBit(dnr_api::ResourceType type) {
  const FirefoxType* firefox_type = Find(type);
  if (!firefox_type ||
      firefox_type->element_type != flat_rule::ElementType_WEBBUNDLE) {
    return 0;
  }
  return 1 << (firefox_type - std::begin(kFirefoxTypes));
}

bool DoesFirefoxTypeMatch(const flat::EmbedderConditions& conditions,
                          uint16_t type_bit) {
  const uint16_t types = conditions.firefox_resource_types();
  return !types || !type_bit || (types & type_bit);
}

ParseResult ComputeFirefoxElementTypes(const dnr_api::Rule& rule,
                                       uint16_t* element_types,
                                       uint16_t* firefox_types) {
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

  const uint16_t all_firefox_types = AllFirefoxTypes();
  TypeBits bits{url_pattern_index::kDefaultFlatElementTypesMask,
                all_firefox_types};
  if (included) {
    bits = GetBits(*included);
  } else if (excluded) {
    // Also for an empty list, which excludes not even main_frame. A rule that
    // excludes every type is valid and matches nothing.
    const TypeBits without = GetBits(*excluded);
    bits.element_types = flat_rule::ElementType_ANY & ~without.element_types;
    bits.firefox_types &= ~without.firefox_types;
  }
  if (bits.firefox_types) {
    bits.element_types |= flat_rule::ElementType_WEBBUNDLE;
  } else {
    bits.element_types &= ~flat_rule::ElementType_WEBBUNDLE;
  }
  *element_types = bits.element_types;
  *firefox_types =
      bits.firefox_types == all_firefox_types ? 0 : bits.firefox_types;
  return ParseResult::SUCCESS;
}

bool HasOnlyChromiumTypes(const std::vector<dnr_api::Rule>& rules) {
  const auto has_firefox_type =
      [](const std::optional<std::vector<dnr_api::ResourceType>>& types) {
        return types && std::ranges::any_of(*types, &Find);
      };
  return std::ranges::none_of(rules, [&](const dnr_api::Rule& rule) {
    return has_firefox_type(rule.condition.resource_types) ||
           has_firefox_type(rule.condition.excluded_resource_types);
  });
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
