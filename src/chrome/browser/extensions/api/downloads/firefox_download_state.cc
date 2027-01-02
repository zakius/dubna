// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/downloads/firefox_download_state.h"

#include <string>
#include <string_view>
#include <utility>

#include "base/files/file_path.h"
#include "chrome/browser/download/download_prefs.h"
#include "chrome/browser/extensions/api/downloads/firefox_download_store.h"
#include "components/download/public/common/download_interrupt_reasons.h"
#include "components/download/public/common/download_item.h"
#include "content/public/browser/download_item_utils.h"
#include "net/base/filename_util.h"
#include "url/gurl.h"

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

// The name that Firefox gives a download() before the server answers: the
// add-on's, or else the address's. The browser may still change it, for a file
// that is there already or for the name that the server sends.
std::string ExpectedFilename(const DownloadItem& item) {
  base::FilePath name = base::FilePath::FromUTF8Unsafe(
                            item.GetSuggestedFilename())
                            .NormalizePathSeparators();
  if (name.empty()) {
    name = net::GenerateFileName(item.GetURL(), /*content_disposition=*/"",
                                 /*referrer_charset=*/"", /*suggested_name=*/"",
                                 /*mime_type=*/"",
                                 /*default_name=*/"download");
  }
  return DownloadPrefs::FromBrowserContext(
             content::DownloadItemUtils::GetBrowserContext(&item))
      ->DownloadPath()
      .Append(name)
      .AsUTF8Unsafe();
}

}  // namespace

base::DictValue FirefoxDownloadState(const DownloadItem& item) {
  // Chromium's IsPaused() stays true when a paused download is cancelled. One
  // that is paused before the server answers can't resume for Chromium, but
  // for resume() it can (DownloadItemImpl::ResumeOnNewRequest()).
  bool paused = item.IsPaused() &&
                (item.CanResume() || item.GetState() == DownloadItem::IN_PROGRESS);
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
  state.Set("canResume", paused || item.CanResume());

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
  if (item.GetTargetFilePath().empty()) {
    chromium_item.Set("filename", ExpectedFilename(item));
  }
  return chromium_item;
}

}  // namespace extensions
