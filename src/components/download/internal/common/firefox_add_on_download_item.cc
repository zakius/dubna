// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

// Firefox add-ons (dubna's webextensions/README.md): what the downloads API
// needs of a download itself (firefox_add_on_). In Firefox, download() makes
// the download before the server answers, a lost connection ends it as
// interrupted, and resume() asks the server for the rest on a new request.
// Chromium makes it from the answer, retries on its own, and keeps the
// connection of a paused download, which may be dead by the time it goes on.

#include <optional>

#include "base/check_op.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "components/download/public/common/download_create_info.h"
#include "components/download/public/common/download_interrupt_reasons.h"
#include "components/download/public/common/download_item_impl.h"
#include "net/http/http_response_headers.h"
#include "url/gurl.h"

namespace download {

void DownloadItemImpl::AwaitFirstResponse() {
  DCHECK_EQ(state_, INITIAL_INTERNAL);
  firefox_add_on_ = true;
  awaits_first_response_ = true;
  // The state of a download whose request has no answer yet. It can be paused,
  // cancelled and removed.
  state_ = RESUMING_INTERNAL;
}

void DownloadItemImpl::TakeFirstResponse(const DownloadCreateInfo& info) {
  DCHECK_EQ(state_, RESUMING_INTERNAL);
  awaits_first_response_ = false;

  // What the constructor for a regular download takes from the response.
  request_info_.url_chain = info.url_chain;
  request_info_.referrer_url = info.referrer_url;
  request_info_.serialized_embedder_download_data =
      info.serialized_embedder_download_data;
  request_info_.tab_url = info.tab_url;
  request_info_.tab_referrer_url = info.tab_referrer_url;
  request_info_.suggested_filename =
      base::UTF16ToUTF8(info.save_info->suggested_name);
  request_info_.remote_address = info.remote_address;
  request_info_.credentials_mode = info.credentials_mode;
  request_info_.fetch_request_mode = info.fetch_request_mode;
  request_info_.isolation_info = info.isolation_info;
  request_info_.fetched_via_service_worker = info.fetched_via_service_worker;
  request_info_.is_non_get_method =
      !info.method.empty() &&
      !base::EqualsCaseInsensitiveASCII(info.method, "GET");
  response_headers_ = info.response_headers;
  content_disposition_ = info.content_disposition;
  mime_type_ = info.mime_type;
  original_mime_type_ = info.original_mime_type;
  total_bytes_ = info.total_bytes;
  last_reason_ = info.result;
  last_modified_time_ = info.last_modified;
  etag_ = info.etag;

  // Start() then takes it for the new download it is, with every check of one.
  state_ = INITIAL_INTERNAL;
}

void DownloadItemImpl::ResumeOnNewRequest() {
  firefox_add_on_ = true;
  // Paused before the server answered: the request is still out.
  if (state_ == RESUMING_INTERNAL && paused_) {
    paused_ = false;
    UpdateObservers();
    return;
  }
  // Only a GET request over HTTP can ask for the rest. A download whose target
  // isn't known yet, for example while the user picks it, goes on as it is.
  if (state_ == IN_PROGRESS_INTERNAL && paused_ && !AllDataSaved() &&
      GetURL().SchemeIsHTTPOrHTTPS() && !request_info_.is_non_get_method &&
      !request_info_.fetched_via_service_worker) {
    // Drops the connection and keeps the data. Resume() tells the observers,
    // so they see one change, from paused to in progress.
    InterruptWithPartialState(GetReceivedBytes(), std::nullopt,
                              DOWNLOAD_INTERRUPT_REASON_NETWORK_FAILED);
  }
  // As the user's: Chromium counts the others, and stops after a few.
  Resume(/*user_resume=*/true);
}

}  // namespace download
