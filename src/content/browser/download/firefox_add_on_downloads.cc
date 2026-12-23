// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

// Firefox add-ons (dubna's webextensions/README.md): Firefox's
// downloads.download() makes the download and answers at once. Chromium's
// makes it from the server's response. For a Firefox add-on
// (DownloadUrlParameters::firefox_add_on()) the download is made first, and the
// request then goes out like that of a resumed one, for a download that exists.
// Its response takes the steps that a new download's takes.
//
// The add-on names the storage partition of its download, a container's or the
// default one (partition_data()), which needn't be that of the page that calls
// download().

#include <memory>
#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "base/memory/scoped_refptr.h"
#include "base/task/bind_post_task.h"
#include "base/time/time.h"
#include "base/uuid.h"
#include "components/download/public/common/download_create_info.h"
#include "components/download/public/common/download_interrupt_reasons.h"
#include "components/download/public/common/download_item_impl.h"
#include "components/download/public/common/download_save_info.h"
#include "components/download/public/common/download_url_parameters.h"
#include "content/browser/blob_storage/chrome_blob_storage_context.h"
#include "content/browser/devtools/devtools_instrumentation.h"
#include "content/browser/download/download_manager_impl.h"
#include "content/public/browser/download_manager_delegate.h"
#include "content/public/browser/download_request_utils.h"
#include "content/public/browser/render_process_host.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"

namespace content {

void DownloadManagerImpl::DownloadUrlInPartition(
    std::unique_ptr<download::DownloadUrlParameters> params) {
  if (params->firefox_add_on()) {
    // A download() from before the manager was ready runs while the manager tells
    // its observers that it is. A new download is told to the same observers, so
    // it waits for a task of its own.
    GetNextId(base::BindPostTaskToCurrentDefault(
        base::BindOnce(&DownloadManagerImpl::CreateFirefoxAddOnDownload,
                       weak_factory_.GetWeakPtr(), std::move(params))));
    return;
  }

  // A blob: URL is known only in the partition of the page that made it, not in
  // a container's or the private profile's.
  scoped_refptr<network::SharedURLLoaderFactory> blob_url_loader_factory;
  RenderProcessHost* process =
      RenderProcessHost::FromID(params->render_process_host_id());
  if (process && params->url().SchemeIsBlob()) {
    blob_url_loader_factory = ChromeBlobStorageContext::URLLoaderFactoryForUrl(
        process->GetStoragePartition(), params->url());
  }
  std::string partition_data = params->partition_data();
  BeginDownloadInternal(std::move(params), std::move(blob_url_loader_factory),
                        /*is_new_download=*/true, partition_data);
}

void DownloadManagerImpl::CreateFirefoxAddOnDownload(
    std::unique_ptr<download::DownloadUrlParameters> params,
    uint32_t id) {
  // BeginDownloadInternal() refuses such a URL with a download of its own.
  if (params->render_process_host_id() >= 0 &&
      !DownloadRequestUtils::IsURLSafe(params->render_process_host_id(),
                                       params->url())) {
    BeginDownloadInternal(std::move(params),
                          /*blob_url_loader_factory=*/nullptr,
                          /*is_new_download=*/true,
                          /*serialized_embedder_download_data=*/std::string());
    return;
  }

  // The response finds the download by its GUID.
  params->set_guid(base::Uuid::GenerateRandomV4().AsLowercaseString());

  auto save_info = std::make_unique<download::DownloadSaveInfo>();
  save_info->suggested_name = params->suggested_name();
  save_info->prompt_for_save_location = params->prompt();
  download::DownloadCreateInfo info(base::Time::Now(), std::move(save_info));
  info.guid = params->guid();
  info.url_chain.push_back(params->url());
  info.referrer_url = params->referrer();
  info.referrer_policy = params->referrer_policy();
  info.request_initiator = params->initiator();
  info.request_headers = params->request_headers();
  info.method = params->method();
  info.fetch_error_body = params->fetch_error_body();
  info.credentials_mode = params->credentials_mode();
  info.fetch_request_mode = params->fetch_request_mode();
  info.isolation_info = params->isolation_info();
  info.has_user_gesture = params->has_user_gesture();
  info.is_content_initiated = params->content_initiated();
  info.transient = params->is_transient();
  info.require_safety_checks = params->require_safety_checks();
  info.download_source = params->download_source();
  info.render_process_id = params->render_process_host_id();
  info.render_frame_id = params->render_frame_host_routing_id();
  info.serialized_embedder_download_data = params->partition_data();

  download::DownloadItemImpl* download = CreateActiveItem(id, info);
  download->AwaitFirstResponse();
  for (auto& observer : observers_) {
    observer.OnDownloadCreated(this, download);
  }
  OnNewDownloadCreated(download);
  std::move(params->callback())
      .Run(download, download::DOWNLOAD_INTERRUPT_REASON_NONE);

  std::string partition_data = params->partition_data();
  BeginDownloadInternal(std::move(params),
                        /*blob_url_loader_factory=*/nullptr,
                        /*is_new_download=*/false, partition_data);
}

download::DownloadItemImpl* DownloadManagerImpl::StartFirefoxAddOnDownload(
    download::DownloadCreateInfo& info,
    download::DownloadItemImpl* download) {
  // InProgressDownloadManager asks this for new downloads only. It is where a
  // policy blocks a URL.
  if (info.result == download::DOWNLOAD_INTERRUPT_REASON_NONE &&
      InterceptDownload(info)) {
    download->Cancel(/*user_cancel=*/true);
    return nullptr;
  }

  download->TakeFirstResponse(info);
  // InProgressDownloadManager keeps a private profile's new downloads out of
  // its database.
  info.is_new_download = true;
  if (delegate_) {
    info.needs_obfuscation = delegate_->ShouldObfuscateDownload(download);
    info.save_info->needs_obfuscation = info.needs_obfuscation;
    info.save_info->total_bytes = info.total_bytes;
  }
  devtools_instrumentation::WillBeginDownload(&info, download);
  return download;
}

}  // namespace content
