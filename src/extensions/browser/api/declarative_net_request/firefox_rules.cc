// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/api/declarative_net_request/firefox_rules.h"

#include <algorithm>
#include <string_view>
#include <utility>

#include "base/containers/fixed_flat_set.h"
#include "base/containers/flat_set.h"
#include "base/functional/bind.h"
#include "base/memory/scoped_refptr.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "extensions/browser/api/declarative_net_request/firefox_request_methods.h"
#include "extensions/browser/api/declarative_net_request/rules_monitor_service.h"
#include "extensions/browser/extension_function.h"
#include "extensions/common/api/declarative_net_request/constants.h"
#include "extensions/common/constants.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/mojom/api_permission_id.mojom-shared.h"
#include "extensions/common/permissions/permissions_data.h"
#include "url/gurl.h"
#include "url/url_canon.h"
#include "url/url_constants.h"
#include "url/url_util.h"

namespace extensions::declarative_net_request {

namespace dnr_api = api::declarative_net_request;

namespace {

using MaybeError = std::optional<std::string>;

// What `rule`, a part of the call's rule at `index`, breaks of the schema.
// Firefox's schema has more limits than Chromium's, so these errors come here
// and not from the bindings.
class SchemaErrors {
 public:
  SchemaErrors(size_t index, bool session_rules)
      : index_(index), session_rules_(session_rules) {}

  std::string Make(std::string_view path, std::string_view what) const {
    return base::StrCat(
        {"Type error for parameter options (Error processing addRules.",
         base::NumberToString(index_), ".", path, ": ", what,
         ") for declarativeNetRequest.",
         session_rules_ ? "updateSessionRules" : "updateDynamicRules", "."});
  }

  template <typename T>
  MaybeError EmptyList(std::string_view path,
                       const std::optional<std::vector<T>>& list) const {
    if (!list || !list->empty()) {
      return std::nullopt;
    }
    return Make(path, "Array requires at least 1 items; you have 0");
  }

  // Firefox's canonicalDomain format.
  MaybeError Domains(
      std::string_view path,
      const std::optional<std::vector<std::string>>& domains) const {
    for (size_t i = 0; domains && i < domains->size(); ++i) {
      const std::string& domain = (*domains)[i];
      const GURL url(base::StrCat({"http://", domain}));
      if (domain.empty() || !url.is_valid() || url.host() != domain) {
        return Make(base::StrCat({path, ".", base::NumberToString(i)}),
                    base::StrCat({"Error: Invalid domain ", domain}));
      }
    }
    return std::nullopt;
  }

 private:
  const size_t index_;
  const bool session_rules_;
};

template <typename T>
bool Overlap(const std::optional<std::vector<T>>& a,
             const std::optional<std::vector<T>>& b) {
  return a && b && std::ranges::any_of(*a, [&b](const T& value) {
           return std::ranges::contains(*b, value);
         });
}

// The pages that Firefox doesn't let an add-on navigate to.
bool IsRefusedRedirect(std::string_view url, std::string_view scheme) {
  static constexpr auto kRefusedSchemes =
      base::MakeFixedFlatSet<std::string_view>(
          {"about", "chrome", "data", "file", "javascript"});
  return kRefusedSchemes.contains(scheme) && url != url::kAboutBlankURL;
}

MaybeError SchemaError(const dnr_api::Rule& rule, const SchemaErrors& errors) {
  const dnr_api::RuleCondition& condition = rule.condition;
  if (auto error = errors.EmptyList("condition.initiatorDomains",
                                    condition.initiator_domains)) {
    return error;
  }
  if (auto error = errors.EmptyList("condition.requestDomains",
                                    condition.request_domains)) {
    return error;
  }
  if (auto error = errors.EmptyList("condition.resourceTypes",
                                    condition.resource_types)) {
    return error;
  }
  if (auto error = errors.EmptyList("condition.requestMethods",
                                    condition.request_methods)) {
    return error;
  }
  if (auto error = errors.EmptyList("condition.tabIds", condition.tab_ids)) {
    return error;
  }
  if (auto error = errors.EmptyList("action.requestHeaders",
                                    rule.action.request_headers)) {
    return error;
  }
  if (auto error = errors.EmptyList("action.responseHeaders",
                                    rule.action.response_headers)) {
    return error;
  }

  if (auto error = errors.Domains("condition.initiatorDomains",
                                  condition.initiator_domains)) {
    return error;
  }
  if (auto error = errors.Domains("condition.excludedInitiatorDomains",
                                  condition.excluded_initiator_domains)) {
    return error;
  }
  if (auto error = errors.Domains("condition.requestDomains",
                                  condition.request_domains)) {
    return error;
  }
  if (auto error = errors.Domains("condition.excludedRequestDomains",
                                  condition.excluded_request_domains)) {
    return error;
  }

  if (!rule.action.redirect) {
    return std::nullopt;
  }
  const dnr_api::Redirect& redirect = *rule.action.redirect;
  if (redirect.url) {
    const std::string& url = *redirect.url;
    const size_t colon = url.find(':');
    const std::string scheme = base::ToLowerASCII(url.substr(0, colon));
    if (colon != std::string::npos && IsRefusedRedirect(url, scheme)) {
      return errors.Make("action.redirect.url",
                         base::StrCat({"Error: Access denied for URL ", scheme,
                                       std::string_view(url).substr(colon)}));
    }
  }
  if (redirect.transform && redirect.transform->scheme) {
    const std::string& scheme = *redirect.transform->scheme;
    if (scheme != url::kHttpScheme && scheme != url::kHttpsScheme &&
        scheme != kExtensionScheme) {
      return errors.Make(
          "action.redirect.transform.scheme",
          base::StrCat({"Invalid enumeration value \"", scheme, "\""}));
    }
  }
  return std::nullopt;
}

MaybeError FilterError(const std::optional<std::string>& filter,
                       std::string_view name) {
  if (!filter) {
    return std::nullopt;
  }
  if (filter->empty()) {
    return base::StrCat({name, " should not be an empty string"});
  }
  if (!base::IsStringASCII(*filter)) {
    return base::StrCat({name, " should not contain non-ASCII characters"});
  }
  return std::nullopt;
}

MaybeError ConditionError(const dnr_api::Rule& rule, bool session_rules) {
  const dnr_api::RuleCondition& condition = rule.condition;
  if (Overlap(condition.resource_types, condition.excluded_resource_types)) {
    return "resourceTypes and excludedResourceTypes should not overlap";
  }
  if (rule.action.type == dnr_api::RuleActionType::kAllowAllRequests) {
    if (!condition.resource_types) {
      return "An allowAllRequests rule must have a non-empty resourceTypes "
             "array";
    }
    if (std::ranges::any_of(
            *condition.resource_types, [](dnr_api::ResourceType type) {
              return type != dnr_api::ResourceType::kMainFrame &&
                     type != dnr_api::ResourceType::kSubFrame;
            })) {
      return "An allowAllRequests rule may only include main_frame/sub_frame "
             "in resourceTypes";
    }
  }
  if (Overlap(condition.request_methods, condition.excluded_request_methods)) {
    return "requestMethods and excludedRequestMethods should not overlap";
  }
  if (!HasLowercaseMethods(condition)) {
    return "request methods must be in lower case";
  }
  if (!session_rules && (condition.tab_ids || condition.excluded_tab_ids)) {
    return "tabIds and excludedTabIds can only be specified in session rules";
  }
  if (Overlap(condition.tab_ids, condition.excluded_tab_ids)) {
    return "tabIds and excludedTabIds should not overlap";
  }

  if (condition.url_filter && condition.regex_filter) {
    return "urlFilter and regexFilter are mutually exclusive";
  }
  if (auto error = FilterError(condition.url_filter, "urlFilter")) {
    return error;
  }
  if (condition.url_filter && condition.url_filter->starts_with("||*")) {
    return "urlFilter should not start with '||*'";
  }
  return FilterError(condition.regex_filter, "regexFilter");
}

MaybeError TransformError(const dnr_api::URLTransform& transform) {
  if (transform.query && transform.query_transform) {
    return "redirect.transform.query and redirect.transform.queryTransform "
           "are mutually exclusive";
  }
  if (transform.port &&
      !std::ranges::all_of(*transform.port, base::IsAsciiDigit<char>)) {
    return "redirect.transform.port should be empty or an integer";
  }
  if (transform.query && !transform.query->empty() &&
      !transform.query->starts_with('?')) {
    return "redirect.transform.query should be empty or start with a '?'";
  }
  if (transform.fragment && !transform.fragment->empty() &&
      !transform.fragment->starts_with('#')) {
    return "redirect.transform.fragment should be empty or start with a '#'";
  }

  // The other parts can hold any text, which a URL escapes.
  GURL::Replacements replacements;
  if (transform.host) {
    replacements.SetHostStr(*transform.host);
  }
  if (transform.port && !transform.port->empty()) {
    replacements.SetPortStr(*transform.port);
  }
  const GURL url = GURL("http://dummy").ReplaceComponents(replacements);
  // GURL escapes a space in a host, where Firefox refuses it.
  if (!url.is_valid() || url.host().find("%20") != std::string_view::npos) {
    return "redirect.transform does not describe a valid URL transformation";
  }
  return std::nullopt;
}

// Whether each \ in `substitution` is before a digit or another \.
bool IsRegexSubstitution(std::string_view substitution) {
  size_t i = 0;
  while ((i = substitution.find('\\', i)) != std::string_view::npos) {
    if (i + 1 == substitution.size() ||
        !(base::IsAsciiDigit(substitution[i + 1]) ||
          substitution[i + 1] == '\\')) {
      return false;
    }
    i += 2;
  }
  return true;
}

MaybeError RedirectError(const dnr_api::Rule& rule) {
  static constexpr char kNoRedirect[] =
      "A redirect rule must have a non-empty action.redirect object";
  if (!rule.action.redirect) {
    return kNoRedirect;
  }
  const dnr_api::Redirect& redirect = *rule.action.redirect;
  const int keys = (redirect.url && !redirect.url->empty()) +
                   redirect.extension_path.has_value() +
                   redirect.transform.has_value() +
                   redirect.regex_substitution.has_value();
  if (keys == 0) {
    return kNoRedirect;
  }
  if (keys > 1) {
    return "redirect.url, redirect.extensionPath, redirect.transform and "
           "redirect.regexSubstitution are mutually exclusive";
  }
  if (redirect.extension_path && !redirect.extension_path->starts_with('/')) {
    return "redirect.extensionPath should start with a '/'";
  }
  if (redirect.transform) {
    return TransformError(*redirect.transform);
  }
  if (redirect.regex_substitution) {
    if (!rule.condition.regex_filter) {
      return "redirect.regexSubstitution requires the regexFilter condition to "
             "be specified";
    }
    if (!IsRegexSubstitution(*redirect.regex_substitution)) {
      return "redirect.regexSubstitution only allows digit or \\ after \\.";
    }
  }
  return std::nullopt;
}

MaybeError HeadersError(
    const std::optional<std::vector<dnr_api::ModifyHeaderInfo>>& headers) {
  if (!headers) {
    return std::nullopt;
  }
  for (const dnr_api::ModifyHeaderInfo& info : *headers) {
    const bool has_value = info.value && !info.value->empty();
    const bool remove = info.operation == dnr_api::HeaderOperation::kRemove;
    if (info.header.empty()) {
      return "header must be non-empty";
    }
    // Chromium's rules can also make the value with a regular expression.
    if (!remove && !has_value && !info.regex_substitution) {
      return "value is required for operations append/set";
    }
    if (remove && has_value) {
      return "value must not be provided for operation remove";
    }
  }
  return std::nullopt;
}

MaybeError ActionError(const dnr_api::Rule& rule) {
  if (rule.action.type == dnr_api::RuleActionType::kRedirect) {
    return RedirectError(rule);
  }
  if (rule.action.type != dnr_api::RuleActionType::kModifyHeaders) {
    return std::nullopt;
  }
  if (!rule.action.request_headers && !rule.action.response_headers) {
    return "A modifyHeaders rule must have a non-empty requestHeaders or "
           "modifyHeaders list";
  }
  if (auto error = HeadersError(rule.action.request_headers)) {
    return error;
  }
  return HeadersError(rule.action.response_headers);
}

void TranslateRedirects(const Extension& extension,
                        std::vector<dnr_api::Rule>& rules,
                        const std::string& from,
                        const std::string& to) {
  const std::string origin = from + "://" + extension.id();
  for (auto& rule : rules) {
    auto& redirect = rule.action.redirect;
    if (!redirect) {
      continue;
    }
    for (auto* url : {&redirect->url, &redirect->regex_substitution}) {
      if (*url && (**url == origin || (*url)->starts_with(origin + "/"))) {
        (*url)->replace(0, from.size(), to);
      }
    }
    // The scheme alone is valid too. Another add-on's host keeps its scheme.
    auto& transform = redirect->transform;
    if (transform &&
        (!transform->host || transform->host == extension.id()) &&
        transform->scheme == from) {
      transform->scheme = to;
    }
  }
}

}  // namespace

void ShowFirefoxRedirects(const Extension& extension,
                          std::vector<dnr_api::Rule>& rules) {
  TranslateRedirects(extension, rules, kExtensionScheme, "moz-extension");
}

std::optional<std::string> PrepareFirefoxRules(
    const Extension& extension,
    std::vector<dnr_api::Rule>& rules,
    bool session_rules) {
  TranslateRedirects(extension, rules, "moz-extension", kExtensionScheme);
  for (size_t i = 0; i < rules.size(); ++i) {
    if (auto error = SchemaError(rules[i], SchemaErrors(i, session_rules))) {
      return error;
    }
  }
  for (dnr_api::Rule& rule : rules) {
    if (auto error = ConditionError(rule, session_rules)) {
      return error;
    }
    if (auto error = ActionError(rule)) {
      return error;
    }
    rule.priority = rule.priority.value_or(kDefaultPriority);
  }
  return std::nullopt;
}

void DropIdsInBothLists(std::optional<std::vector<int>>& disable,
                        std::optional<std::vector<int>>& enable) {
  if (!disable || !enable) {
    return;
  }
  const base::flat_set<int> disable_ids(*disable);
  const base::flat_set<int> enable_ids(*enable);
  std::erase_if(*disable, [&](int id) { return enable_ids.contains(id); });
  std::erase_if(*enable, [&](int id) { return disable_ids.contains(id); });
}

std::optional<std::string> FirefoxTestPermissionError(
    const Extension& extension) {
  if (!IsFirefoxAddOn(extension) ||
      extension.permissions_data()->HasAPIPermission(
          mojom::APIPermissionID::kDeclarativeNetRequestFeedback)) {
    return std::nullopt;
  }
  return "testMatchOutcome() needs the declarativeNetRequestFeedback "
         "permission";
}

bool RunsAfterFirefoxRulesetsLoad(ExtensionFunction* function) {
  auto run_again = [](scoped_refptr<ExtensionFunction> function) {
    function->Run().Execute();
  };
  return RulesMonitorService::Get(function->browser_context())
      ->RunAfterFirefoxRulesetsLoad(
          *function->extension(),
          base::BindOnce(run_again, base::WrapRefCounted(function)));
}

}  // namespace extensions::declarative_net_request
