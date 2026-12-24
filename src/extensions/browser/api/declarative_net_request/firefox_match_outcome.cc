// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/api/declarative_net_request/firefox_match_outcome.h"

#include <algorithm>
#include <functional>
#include <iterator>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/time/time.h"
#include "extensions/browser/api/declarative_net_request/composite_matcher.h"
#include "extensions/browser/api/declarative_net_request/constants.h"
#include "extensions/browser/api/declarative_net_request/request_action.h"
#include "extensions/browser/api/declarative_net_request/request_params.h"
#include "extensions/browser/api/declarative_net_request/rules_monitor_service.h"
#include "extensions/browser/api/declarative_net_request/ruleset_manager.h"
#include "extensions/browser/api/declarative_net_request/utils.h"
#include "extensions/browser/api/web_request/permission_helper.h"
#include "extensions/browser/api/web_request/web_request_permissions.h"
#include "extensions/browser/extension_prefs.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/browser/install_prefs_helper.h"
#include "extensions/common/api/web_request/web_request_resource_type.h"
#include "extensions/common/constants.h"
#include "extensions/common/extension.h"
#include "extensions/common/extension_id.h"
#include "extensions/common/extension_set.h"
#include "extensions/common/firefox_gecko_id.h"
#include "extensions/common/manifest.h"
#include "extensions/common/permissions/permissions_data.h"
#include "url/gurl.h"
#include "url/origin.h"
#include "url/scheme_host_port.h"
#include "url/url_constants.h"

namespace extensions::declarative_net_request {

namespace {

using PageAccess = PermissionsData::PageAccess;

constexpr RulesetMatchingStage kStage = RulesetMatchingStage::kOnBeforeRequest;

// An extension's rules that match.
struct Matches {
  // The rule that decides over the request, if any.
  std::optional<RequestAction> action;
  std::vector<RequestAction> modify_headers;
};

// The extensions with rules, the one updated last first, as Firefox and
// RulesetManager order them.
std::vector<ExtensionId> ExtensionsByUpdateTime(
    content::BrowserContext* browser_context,
    const RulesetManager& manager) {
  const ExtensionPrefs* prefs = ExtensionPrefs::Get(browser_context);
  std::vector<std::pair<base::Time, ExtensionId>> extensions;
  for (const ExtensionId& id : manager.GetExtensionsWithRulesets()) {
    extensions.emplace_back(GetLastUpdateTime(prefs, id), id);
  }
  std::ranges::sort(extensions, std::greater<>());

  std::vector<ExtensionId> ids;
  for (auto& [time, id] : extensions) {
    ids.push_back(std::move(id));
  }
  return ids;
}

// Which rule wins over those of other extensions, the lowest first.
int Precedence(const RequestAction& action) {
  if (action.IsBlockOrCollapse()) {
    return 1;
  }
  return action.IsRedirectOrUpgrade() ? 2 : 3;
}

// Whether an add-on's rules see the requests of a page at `url`: a web page, a
// file, a data: URL or a page of an extension.
bool IsTestInitiator(const GURL& url) {
  return url.SchemeIsHTTPOrHTTPS() || url.SchemeIsWSOrWSS() ||
         url.SchemeIsFile() || url.SchemeIs(url::kDataScheme) ||
         url.SchemeIs(kExtensionScheme);
}

}  // namespace

api::declarative_net_request::TestMatchOutcomeResult FirefoxMatchOutcome(
    content::BrowserContext* browser_context,
    const Extension& caller,
    const GURL& url,
    const GURL& initiator_url,
    int tab_id,
    api::declarative_net_request::ResourceType type,
    const RequestParams& params,
    bool include_other_extensions) {
  if (!url.SchemeIsHTTPOrHTTPS() && !url.SchemeIsWSOrWSS()) {
    return {};
  }
  if (!initiator_url.is_empty() && !IsTestInitiator(initiator_url)) {
    return {};
  }

  const RulesetManager& manager =
      *RulesMonitorService::Get(browser_context)->ruleset_manager();
  PermissionHelper* permission_helper = PermissionHelper::Get(browser_context);
  const WebRequestResourceType resource_type = GetWebRequestResourceType(type);

  // Empty when the test names no initiator.
  const url::Origin initiator = initiator_url.is_empty()
                                    ? url::Origin()
                                    : url::Origin::Create(initiator_url);
  const url::SchemeHostPort& initiator_tuple =
      initiator.GetTupleOrPrecursorTupleIfOpaque();

  auto find_matches = [&](const ExtensionId& id) {
    Matches matches;
    const CompositeMatcher* matcher = manager.GetMatcherForExtension(id);
    if (!matcher) {
      return matches;
    }
    // RulesetManager::ShouldEvaluateRulesetForRequest()'s checks. A test isn't
    // a request of a private window.
    if (resource_type != WebRequestResourceType::MAIN_FRAME &&
        initiator_tuple.scheme() == kExtensionScheme &&
        initiator_tuple.host() != id) {
      return matches;
    }
    auto get_access = [&](WebRequestPermissions::HostPermissionsCheck check) {
      return WebRequestPermissions::CanExtensionAccessURL(
          permission_helper, id, url, tab_id, /*crosses_incognito=*/false,
          check, initiator, resource_type);
    };
    if (get_access(WebRequestPermissions::DO_NOT_CHECK_HOST) ==
        PageAccess::kDenied) {
      return matches;
    }
    const PageAccess access = get_access(
        WebRequestPermissions::REQUIRE_HOST_PERMISSION_FOR_URL_AND_INITIATOR);
    if (access == PageAccess::kDenied &&
        matcher->host_permissions_always_required() ==
            HostPermissionsAlwaysRequired::kTrue) {
      return matches;
    }

    matches.action = matcher->GetAction(params, kStage, access).action;
    if (access == PageAccess::kAllowed) {
      matches.modify_headers = matcher->GetModifyHeadersActions(params, kStage);
    }
    return matches;
  };

  std::vector<ExtensionId> ids =
      include_other_extensions
          ? ExtensionsByUpdateTime(browser_context, manager)
          : std::vector<ExtensionId>{caller.id()};
  std::vector<Matches> all_matches;
  std::optional<size_t> winner;
  for (const ExtensionId& id : ids) {
    all_matches.push_back(find_matches(id));
    const std::optional<RequestAction>& action = all_matches.back().action;
    if (action && (!winner || Precedence(*action) <
                                  Precedence(*all_matches[*winner].action))) {
      winner = all_matches.size() - 1;
    }
  }

  std::vector<RequestAction> actions;
  if (winner && !all_matches[*winner].action->IsAllowOrAllowAllRequests()) {
    actions.push_back(std::move(*all_matches[*winner].action));
  } else {
    if (winner &&
        all_matches[*winner].action->type == RequestAction::Type::ALLOW) {
      actions.push_back(all_matches[*winner].action->Clone());
    }
    for (Matches& matches : all_matches) {
      if (matches.action &&
          matches.action->type == RequestAction::Type::ALLOW_ALL_REQUESTS) {
        actions.push_back(std::move(*matches.action));
      }
    }
    for (Matches& matches : all_matches) {
      std::ranges::move(matches.modify_headers, std::back_inserter(actions));
    }
  }

  api::declarative_net_request::TestMatchOutcomeResult result;
  const ExtensionSet& enabled =
      ExtensionRegistry::Get(browser_context)->enabled_extensions();
  for (const RequestAction& action : actions) {
    const Extension* extension = enabled.GetByID(action.extension_id);
    if (!extension) {
      continue;
    }
    api::declarative_net_request::MatchedRule rule;
    rule.rule_id = action.rule_id;
    rule.ruleset_id = GetPublicRulesetID(*extension, action.ruleset_id);
    if (extension != &caller) {
      std::string gecko_id(GeckoId(*extension->manifest()->value()));
      rule.extension_id = gecko_id.empty() ? extension->id() : gecko_id;
    }
    result.matched_rules.push_back(std::move(rule));
  }
  return result;
}

}  // namespace extensions::declarative_net_request
