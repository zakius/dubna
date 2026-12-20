// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/downloads/firefox_download_state.h"

#include <optional>
#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "chrome/common/extensions/api/downloads.h"
#include "components/download/public/common/download_interrupt_reasons.h"
#include "components/download/public/common/download_item.h"
#include "extensions/common/firefox_add_on.h"

namespace extensions {

namespace {

using download::DownloadItem;

bool MatchesState(const base::DictValue& wanted, const DownloadItem& item) {
  base::DictValue state = FirefoxDownloadState(item);
  for (const auto [field, value] : wanted) {
    const base::Value* actual = state.Find(field);
    if (!actual || *actual != value) {
      return false;
    }
  }
  return true;
}

}  // namespace

base::DictValue FirefoxDownloadState(const DownloadItem& item) {
  // Chromium's IsPaused() stays true when a paused download is cancelled.
  bool paused = item.IsPaused() && item.CanResume();
  bool complete = item.GetState() == DownloadItem::COMPLETE;

  base::DictValue state;
  if (complete) {
    state.Set("state", "complete");
  } else if (item.GetState() == DownloadItem::IN_PROGRESS && !paused) {
    state.Set("state", "in_progress");
  } else {
    state.Set("state", "interrupted");
  }
  state.Set("paused", paused);
  state.Set("canResume", item.CanResume());

  if (paused || item.GetState() == DownloadItem::CANCELLED) {
    state.Set("error", "USER_CANCELED");
  } else if (item.GetState() == DownloadItem::INTERRUPTED) {
    download::DownloadInterruptReason reason = item.GetLastReason();
    // The one reason that the API has under another name.
    if (reason == download::DOWNLOAD_INTERRUPT_REASON_LOCAL_DOWNLOAD_BLOCKED) {
      reason = download::DOWNLOAD_INTERRUPT_REASON_FILE_BLOCKED;
    }
    state.Set("error", download::DownloadInterruptReasonToString(reason));
  }

  state.Set("exists", complete && !item.GetFileExternallyRemoved());

  // Chromium has 0 for an unknown size.
  double total_bytes = static_cast<double>(item.GetTotalBytes());
  state.Set("totalBytes", total_bytes > 0 || complete ? total_bytes : -1.0);
  state.Set("fileSize", complete ? total_bytes : -1.0);
  return state;
}

base::DictValue FirefoxDownloadItem(const DownloadItem& item,
                                    base::DictValue chromium_item) {
  base::DictValue state = FirefoxDownloadState(item);
  // Chromium keeps the last speed of a cancelled download, and goes on
  // estimating its end.
  if (*state.FindString("state") != "in_progress") {
    chromium_item.Remove("estimatedEndTime");
  }
  chromium_item.Remove("error");
  chromium_item.Merge(std::move(state));
  return chromium_item;
}

DownloadQuery::FilterCallback TakeFirefoxDownloadFilter(
    const Extension* extension,
    api::downloads::DownloadQuery& query) {
  if (!extension || !IsFirefoxAddOn(*extension)) {
    return DownloadQuery::FilterCallback();
  }

  base::DictValue fields = query.ToValue();
  base::DictValue wanted;
  for (const char* field :
       {"state", "paused", "error", "exists", "totalBytes", "fileSize"}) {
    if (std::optional<base::Value> value = fields.Extract(field)) {
      wanted.Set(field, std::move(*value));
    }
  }
  if (wanted.empty()) {
    return DownloadQuery::FilterCallback();
  }

  // Chromium's query ignores `error` and `fileSize`.
  query.state = api::downloads::State::kNone;
  query.paused.reset();
  query.exists.reset();
  query.total_bytes.reset();
  return base::BindRepeating(&MatchesState, std::move(wanted));
}

}  // namespace extensions
