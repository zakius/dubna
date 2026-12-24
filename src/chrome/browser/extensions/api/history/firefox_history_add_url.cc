// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/history/firefox_history_add_url.h"

#include <optional>

#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "base/time/time.h"
#include "components/history/core/browser/history_service.h"
#include "components/history/core/browser/history_types.h"
#include "ui/base/page_transition_types.h"
#include "url/gurl.h"

namespace extensions {

namespace {

using api::history::TransitionType;

// The transitions that Firefox's history has.
std::optional<ui::PageTransition> ToPageTransition(TransitionType transition) {
  switch (transition) {
    case TransitionType::kNone:
    case TransitionType::kLink:
      return ui::PAGE_TRANSITION_LINK;
    case TransitionType::kTyped:
      return ui::PAGE_TRANSITION_TYPED;
    case TransitionType::kAutoBookmark:
      return ui::PAGE_TRANSITION_AUTO_BOOKMARK;
    case TransitionType::kAutoSubframe:
      return ui::PAGE_TRANSITION_AUTO_SUBFRAME;
    case TransitionType::kManualSubframe:
      return ui::PAGE_TRANSITION_MANUAL_SUBFRAME;
    case TransitionType::kReload:
      return ui::PAGE_TRANSITION_RELOAD;
    default:
      return std::nullopt;
  }
}

}  // namespace

std::string AddFirefoxHistoryUrl(
    history::HistoryService& service,
    const GURL& url,
    const api::history::AddUrl::Params::Details& details) {
  std::optional<ui::PageTransition> transition =
      ToPageTransition(details.transition);
  if (!transition) {
    return base::StrCat({"|", api::history::ToString(details.transition),
                         "| is not a supported transition for history"});
  }

  const base::Time now = base::Time::Now();
  base::Time time = now;
  if (details.visit_time) {
    time = base::Time::FromMillisecondsSinceUnixEpoch(*details.visit_time);
    if (time > now) {
      return "Invalid value for property 'date': a visit can't be in the "
             "future";
    }
  }

  std::optional<std::u16string> title;
  if (details.title) {
    title = base::UTF8ToUTF16(*details.title);
  }
  service.AddPage(history::HistoryAddPageArgs(
      url, time, /*context_id=*/0, /*nav_entry_id=*/0,
      /*local_navigation_id=*/std::nullopt, /*referrer=*/GURL(),
      history::RedirectList(), *transition, /*hidden=*/false,
      history::SOURCE_EXTENSION, history::VisitResponseCodeCategory::kNot404,
      /*did_replace_entry=*/false, /*consider_for_ntp_most_visited=*/true,
      history::VisitContextEphemerality::kNotEphemeral, title));
  return std::string();
}

}  // namespace extensions
