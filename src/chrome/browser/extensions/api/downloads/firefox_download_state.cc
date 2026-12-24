// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/downloads/firefox_download_state.h"

#include <string>
#include <string_view>
#include <utility>

#include "chrome/browser/extensions/api/downloads/firefox_download_store.h"
#include "components/download/public/common/download_interrupt_reasons.h"
#include "components/download/public/common/download_item.h"

namespace extensions {

using download::DownloadItem;

namespace {

// Firefox names what an HTTP error says. Of other failures it names only the
// side that failed.
std::string_view FirefoxError(download::DownloadInterruptReason reason) {
  switch (reason) {
    case download::DOWNLOAD_INTERRUPT_REASON_SERVER_BAD_CONTENT:
      return "SERVER_BAD_CONTENT";
    case download::DOWNLOAD_INTERRUPT_REASON_SERVER_FAILED:
      return "SERVER_FAILED";
    case download::DOWNLOAD_INTERRUPT_REASON_SERVER_FORBIDDEN:
      return "SERVER_FORBIDDEN";
    case download::DOWNLOAD_INTERRUPT_REASON_SERVER_UNAUTHORIZED:
      return "SERVER_UNAUTHORIZED";
    default:
      break;
  }
  std::string name = download::DownloadInterruptReasonToString(reason);
  if (name.starts_with("NETWORK_") || name.starts_with("SERVER_")) {
    return "NETWORK_FAILED";
  }
  if (name.starts_with("USER_")) {
    return "USER_CANCELED";
  }
  if (reason == download::DOWNLOAD_INTERRUPT_REASON_CRASH) {
    return "CRASH";
  }
  return "FILE_FAILED";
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
    state.Set("error", FirefoxError(item.GetLastReason()));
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
  chromium_item.Set("cookieStoreId", FirefoxDownloadCookieStoreId(item));
  return chromium_item;
}

}  // namespace extensions
