// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/api/declarative_net_request/firefox_request_methods.h"

#include <algorithm>
#include <vector>

#include "base/strings/strcat.h"
#include "base/strings/string_util.h"

namespace extensions::declarative_net_request {

namespace dnr_api = api::declarative_net_request;

namespace {

// The first method in the lists of `condition` that `refuses` refuses.
template <typename Refuses>
const std::string* FindMethod(const dnr_api::RuleCondition& condition,
                              Refuses refuses) {
  for (const auto* methods :
       {&condition.request_methods, &condition.excluded_request_methods}) {
    if (!*methods) {
      continue;
    }
    auto it = std::ranges::find_if(**methods, refuses);
    if (it != (*methods)->end()) {
      return &*it;
    }
  }
  return nullptr;
}

// The first method of `condition` that isn't in Chromium's list.
const std::string* FindUnknownMethod(const dnr_api::RuleCondition& condition) {
  return FindMethod(condition, [](const std::string& method) {
    return dnr_api::ParseRequestMethod(method) == dnr_api::RequestMethod::kNone;
  });
}

bool Contains(const flatbuffers::Vector<
                  flatbuffers::Offset<flatbuffers::String>>& methods,
              std::string_view method) {
  return std::ranges::any_of(
      methods, [method](const flatbuffers::String* name) {
        return base::EqualsCaseInsensitiveASCII(name->string_view(), method);
      });
}

}  // namespace

bool HasLowercaseMethods(const dnr_api::RuleCondition& condition) {
  return !FindMethod(condition, [](const std::string& method) {
    return std::ranges::any_of(method, base::IsAsciiUpper<char>);
  });
}

bool HasOnlyChromiumMethods(const std::vector<dnr_api::Rule>& rules) {
  return std::ranges::none_of(rules, [](const dnr_api::Rule& rule) {
    return FindUnknownMethod(rule.condition);
  });
}

std::optional<std::u16string> StaticRuleMethodsError(
    const dnr_api::RuleCondition& condition,
    bool firefox_add_on) {
  if (firefox_add_on) {
    if (HasLowercaseMethods(condition)) {
      return std::nullopt;
    }
    return u"request methods must be in lower case";
  }
  const std::string* unknown = FindUnknownMethod(condition);
  if (!unknown) {
    return std::nullopt;
  }
  // The text of the generated parser for a value that isn't in an enum.
  return base::StrCat(
      {u"'RequestMethod': ", dnr_api::GetRequestMethodParseError(*unknown)});
}

bool DoesOtherMethodMatch(const flat::EmbedderConditions& conditions,
                          std::optional<std::string_view> other_method) {
  if (!other_method) {
    return true;
  }
  const auto* included = conditions.other_request_methods_included();
  if (included && !Contains(*included, *other_method)) {
    return false;
  }
  const auto* excluded = conditions.other_request_methods_excluded();
  return !excluded || !Contains(*excluded, *other_method);
}

}  // namespace extensions::declarative_net_request
