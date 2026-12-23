// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/downloads/firefox_download_query.h"

#include <algorithm>
#include <string_view>
#include <utility>

#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/i18n/case_conversion.h"
#include "base/i18n/time_formatting.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "base/time/time.h"
#include "chrome/browser/extensions/api/downloads/firefox_download_state.h"
#include "chrome/browser/extensions/api/downloads/firefox_download_store.h"
#include "components/download/public/common/download_item.h"
#include "content/public/browser/download_item_utils.h"
#include "extensions/common/firefox_add_on.h"
#include "url/gurl.h"

namespace extensions {

namespace {

using download::DownloadItem;

std::u16string Lower(std::string_view text) {
  return base::i18n::ToLower(base::UTF8ToUTF16(text));
}

// Whether `url` and `filename` hold each term, and none of the terms after a
// "-".
bool MatchesTerms(const std::vector<std::string>& terms,
                  const std::u16string& url,
                  const std::u16string& filename) {
  for (const std::string& term : terms) {
    bool negative = term.starts_with('-');
    std::u16string text = Lower(negative ? term.substr(1) : term);
    bool found = url.contains(text) || filename.contains(text);
    if (found == negative) {
      return false;
    }
  }
  return true;
}

// Whether `time` is in the bounds, ISO strings of the form that
// TimeFormatAsIso8601() writes, so that they sort as their times do. A year
// after 9999 starts with a "+", and no download has one.
bool IsBetween(base::Time time,
               const std::optional<std::string>& after,
               const std::optional<std::string>& before) {
  if (!after && !before) {
    return true;
  }
  if (time.is_null()) {
    return false;
  }
  std::string iso = base::TimeFormatAsIso8601(time);
  return (!after || (!after->starts_with('+') && iso >= *after)) &&
         (!before || before->starts_with('+') || iso <= *before);
}

bool Matches(const api::downloads::DownloadQuery& query,
             const base::DictValue& wanted_state,
             const DownloadItem& item) {
  std::u16string url = Lower(item.GetOriginalUrl().spec());
  std::u16string filename =
      base::i18n::ToLower(item.GetTargetFilePath().LossyDisplayName());
  if ((query.query && !MatchesTerms(*query.query, url, filename)) ||
      (query.url && Lower(*query.url) != url) ||
      (query.filename && Lower(*query.filename) != filename) ||
      (query.cookie_store_id &&
       *query.cookie_store_id != FirefoxDownloadCookieStoreId(item)) ||
      !IsBetween(item.GetStartTime(), query.started_after,
                 query.started_before) ||
      !IsBetween(item.GetEndTime(), query.ended_after, query.ended_before)) {
    return false;
  }

  base::DictValue state = FirefoxDownloadState(item);
  for (const auto [field, value] : wanted_state) {
    const base::Value* actual = state.Find(field);
    if (!actual || *actual != value) {
      return false;
    }
  }

  // An unknown size, -1, is in no range.
  double total_bytes = *state.FindDouble("totalBytes");
  if (query.total_bytes_greater &&
      (total_bytes < 0 || total_bytes <= *query.total_bytes_greater)) {
    return false;
  }
  return !query.total_bytes_less ||
         (total_bytes >= 0 && total_bytes < *query.total_bytes_less);
}

// Whether `left` comes before `right` by `order_by`. A property that a
// download lacks comes first.
bool ComesBefore(const std::vector<std::string>& order_by,
                 const base::DictValue& left,
                 const base::DictValue& right) {
  const base::Value none;
  for (std::string_view field : order_by) {
    bool reverse = field.starts_with('-');
    if (reverse) {
      field.remove_prefix(1);
    }
    const base::Value* left_value = left.Find(field);
    const base::Value* right_value = right.Find(field);
    const base::Value& a = left_value ? *left_value : none;
    const base::Value& b = right_value ? *right_value : none;
    if (a != b) {
      return reverse ? b < a : a < b;
    }
  }
  return false;
}

}  // namespace

// static
std::unique_ptr<FirefoxDownloadQuery> FirefoxDownloadQuery::Take(
    const Extension* extension,
    api::downloads::DownloadQuery& query) {
  if (!extension || !IsFirefoxAddOn(*extension)) {
    return nullptr;
  }
  return std::make_unique<FirefoxDownloadQuery>(query);
}

FirefoxDownloadQuery::FirefoxDownloadQuery(
    api::downloads::DownloadQuery& query) {
  // Chromium's query ignores `error` and `fileSize`.
  base::DictValue fields = query.ToValue();
  for (const char* field :
       {"state", "paused", "error", "exists", "totalBytes", "fileSize"}) {
    if (std::optional<base::Value> value = fields.Extract(field)) {
      state_.Set(field, std::move(*value));
    }
  }
  query.state = api::downloads::State::kNone;
  query.paused.reset();
  query.exists.reset();
  query.total_bytes.reset();

  taken_.query = std::exchange(query.query, std::nullopt);
  taken_.url = std::exchange(query.url, std::nullopt);
  taken_.filename = std::exchange(query.filename, std::nullopt);
  taken_.cookie_store_id = std::exchange(query.cookie_store_id, std::nullopt);
  taken_.started_before = std::exchange(query.started_before, std::nullopt);
  taken_.started_after = std::exchange(query.started_after, std::nullopt);
  taken_.ended_before = std::exchange(query.ended_before, std::nullopt);
  taken_.ended_after = std::exchange(query.ended_after, std::nullopt);
  taken_.total_bytes_greater =
      std::exchange(query.total_bytes_greater, std::nullopt);
  taken_.total_bytes_less = std::exchange(query.total_bytes_less, std::nullopt);
  taken_.order_by = std::exchange(query.order_by, std::nullopt);
  // 0 stands for no limit, in Chromium too, which has 1000 without one.
  taken_.limit = std::exchange(query.limit, 0);

  // Chromium's filters match these once they ignore case.
  for (std::optional<std::string>* regex :
       {&query.url_regex, &query.filename_regex}) {
    if (*regex) {
      *regex = base::StrCat({"(?i)", **regex});
    }
  }
}

FirefoxDownloadQuery::~FirefoxDownloadQuery() = default;

DownloadQuery::FilterCallback FirefoxDownloadQuery::Filter() const {
  return base::BindRepeating(&Matches, taken_.Clone(), state_.Clone());
}

void FirefoxDownloadQuery::OrderAndLimit(
    base::FunctionRef<base::DictValue(DownloadItem*, content::BrowserContext*)>
        to_json,
    DownloadQuery::DownloadVector& downloads) const {
  // The oldest first, which orderBy keeps where its fields are equal.
  std::ranges::sort(downloads, {}, &DownloadItem::GetId);
  if (taken_.order_by) {
    std::vector<std::pair<base::DictValue, DownloadItem*>> items;
    for (DownloadItem* download : downloads) {
      base::DictValue json = to_json(
          download, content::DownloadItemUtils::GetBrowserContext(download));
      items.emplace_back(FirefoxDownloadItem(*download, std::move(json)),
                         download);
    }
    std::ranges::stable_sort(items, [this](const auto& left,
                                           const auto& right) {
      return ComesBefore(*taken_.order_by, left.first, right.first);
    });
    std::ranges::transform(items, downloads.begin(),
                           [](const auto& item) { return item.second; });
  }

  int limit = taken_.limit.value_or(0);
  if (limit != 0 && downloads.size() > static_cast<size_t>(std::max(limit, 0))) {
    downloads.resize(std::max(limit, 0));
  }
}

}  // namespace extensions
