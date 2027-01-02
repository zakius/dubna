// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/api/web_request/firefox_response_filters.h"

#include <utility>

#include "base/byte_size.h"
#include "base/functional/bind.h"
#include "base/memory/scoped_refptr.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/task/bind_post_task.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/thread_pool.h"
#include "content/public/browser/network_service_instance.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "extensions/browser/api/web_request/firefox_response_filter_pump.h"
#include "extensions/browser/api/web_request/permission_helper.h"
#include "extensions/browser/api/web_request/web_request_api.h"
#include "extensions/browser/api/web_request/web_request_info.h"
#include "extensions/browser/api/web_request/web_request_permissions.h"
#include "extensions/browser/extension_web_contents_observer.h"
#include "extensions/browser/firefox_event_page.h"
#include "extensions/common/api/web_request/web_request_resource_type.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/mojom/api_permission_id.mojom.h"
#include "extensions/common/permissions/permissions_data.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "net/http/http_request_headers.h"
#include "net/http/http_response_headers.h"
#include "services/network/public/cpp/content_decoding_interceptor.h"
#include "services/network/public/cpp/loading_params.h"
#include "services/network/public/mojom/cache_storage_side_data_writer.mojom.h"
#include "services/network/public/mojom/network_service.mojom.h"
#include "services/network/public/mojom/url_response_head.mojom.h"

namespace extensions {

namespace {

using mojom::APIPermissionID;

// Firefox's errors (toolkit/components/extensions/webrequest/StreamFilter.cpp
// and StreamFilterParent.cpp).
constexpr char kInvalidRequestId[] = "Invalid request ID";
constexpr char kChannelRedirected[] = "Channel redirected";

void Fail(mojo::PendingRemote<mojom::FirefoxResponseFilter> filter,
          const char* error) {
  mojo::Remote<mojom::FirefoxResponseFilter>(std::move(filter))->OnError(error);
}

// Makes the head of a response fit a body that filters may change.
void FitHeadToFilteredBody(
    network::mojom::URLResponseHead& head,
    std::optional<mojo_base::BigBuffer>& cached_metadata) {
  head.content_length = -1;
  if (head.headers) {
    // webRequest's later events show the server's headers, so they stay.
    head.headers = base::MakeRefCounted<net::HttpResponseHeaders>(
        head.headers->raw_headers());
    head.headers->RemoveHeader(net::HttpRequestHeaders::kContentLength);
  }
  // A script's cached bytecode is only for the script it was made from.
  cached_metadata.reset();
  head.cache_storage_side_data_writer.reset();
  head.should_use_source_hash_for_js_code_cache = true;
}

}  // namespace

FirefoxResponseFilters::FirefoxResponseFilters() = default;

FirefoxResponseFilters::~FirefoxResponseFilters() {
  ReportRedirected();
  for (Filter& filter : filters_) {
    Fail(std::move(filter.filter), kInvalidRequestId);
  }
}

void FirefoxResponseFilters::Add(
    mojo::PendingRemote<mojom::FirefoxResponseFilter> filter,
    mojo::PendingReceiver<mojom::FirefoxResponseFilterHost> host,
    std::unique_ptr<FirefoxEventPageKeepalive> keepalive) {
  filters_.emplace_back(std::move(filter), std::move(host),
                        std::move(keepalive));
}

void FirefoxResponseFilters::OnRedirect(const WebRequestInfo& request) {
  // A redirected document starts anew in Firefox, so its filters never see a
  // channel.
  const bool is_document =
      request.web_request_type == WebRequestResourceType::MAIN_FRAME ||
      request.web_request_type == WebRequestResourceType::SUB_FRAME;
  for (Filter& filter : filters_) {
    redirected_.emplace_back(
        std::move(filter.filter),
        is_document ? kInvalidRequestId : kChannelRedirected);
  }
  filters_.clear();
}

void FirefoxResponseFilters::Start(
    network::mojom::URLResponseHead& head,
    mojo::ScopedDataPipeConsumerHandle& body,
    std::optional<mojo_base::BigBuffer>& cached_metadata,
    CompletionCallback complete) {
  ReportRedirected();
  // Without a body there is nothing to filter: the destructor fails the
  // filters.
  if (filters_.empty() || !body) {
    return;
  }

  if (!head.client_side_content_decoding_types.empty()) {
    // The page would decode the body: a filter gets it decoded, as in Firefox.
    decoded_.reset();
    network::ContentDecodingInterceptor::DecodeOnNetworkService(
        *content::GetNetworkService(), head.client_side_content_decoding_types,
        body, network::ContentDecodingInterceptor::ClientType::kDownload,
        base::BindOnce(&FirefoxResponseFilters::OnDecoded,
                       weak_factory_.GetWeakPtr()));
    if (decoded_) {
      // It couldn't make a pipe, and left the body as it was.
      return;
    }
    head.client_side_content_decoding_types.clear();
  }

  // The filters of one response share a sequence, so that a filter that ends
  // the response is reported before the page's body ends.
  const scoped_refptr<base::SequencedTaskRunner> pumps =
      base::ThreadPool::CreateSequencedTaskRunner(
          {base::TaskPriority::USER_BLOCKING,
           base::TaskShutdownBehavior::SKIP_ON_SHUTDOWN});
  while (!filters_.empty()) {
    Filter filter = std::move(filters_.back());
    filters_.pop_back();
    mojo::ScopedDataPipeProducerHandle output;
    mojo::ScopedDataPipeConsumerHandle next_input;
    if (mojo::CreateDataPipe(network::GetDataPipeDefaultAllocationSize(),
                             output, next_input) != MOJO_RESULT_OK) {
      Fail(std::move(filter.filter), kInvalidRequestId);
      continue;
    }
    ++page_filter_;
    keepalives_[page_filter_] = std::move(filter.keepalive);
    pumps->PostTask(
        FROM_HERE,
        base::BindOnce(&FirefoxResponseFilterPump::Start,
                       std::move(filter.filter), std::move(filter.host),
                       std::move(body), std::move(output),
                       base::BindPostTaskToCurrentDefault(base::BindOnce(
                           &FirefoxResponseFilters::OnFilterDone,
                           weak_factory_.GetWeakPtr(), page_filter_))));
    body = std::move(next_input);
  }
  if (page_filter_ > 0) {
    FitHeadToFilteredBody(head, cached_metadata);
    complete_ = std::move(complete);
  }
}

bool FirefoxResponseFilters::HoldCompletion(
    const network::URLLoaderCompletionStatus& status) {
  if (!complete_) {
    return false;
  }
  network_status_ = status;
  // The page's body may have ended first. May delete this object.
  MaybeComplete();
  return true;
}

void FirefoxResponseFilters::ReportRedirected() {
  for (FailedFilter& failed : redirected_) {
    Fail(std::move(failed.filter), failed.error);
  }
  redirected_.clear();
}

void FirefoxResponseFilters::OnDecoded(net::Error result) {
  decoded_ = result;
  MaybeComplete();
}

void FirefoxResponseFilters::OnFilterDone(int filter,
                                          bool closed,
                                          uint64_t size) {
  keepalives_.erase(filter);
  closed_ |= closed;
  if (filter == page_filter_) {
    page_body_size_ = size;
    MaybeComplete();
  }
}

void FirefoxResponseFilters::MaybeComplete() {
  if (!complete_ || !page_body_size_) {
    return;
  }
  // A response that an add-on ended is complete, whatever the network does.
  if (!closed_ && (!network_status_ || !decoded_)) {
    return;
  }
  network::URLLoaderCompletionStatus status =
      network_status_.value_or(network::URLLoaderCompletionStatus(net::OK));
  if (closed_) {
    status.error_code = net::OK;
  } else if (status.error_code == net::OK) {
    status.error_code = *decoded_;
  }
  status.decoded_body_length = base::ByteSize(*page_body_size_);
  // Deletes this object.
  std::move(complete_).Run(status);
}

bool MayFilterFirefoxResponse(const WebRequestInfo& request,
                              content::BrowserContext* request_context,
                              const Extension& extension,
                              content::BrowserContext* extension_context) {
  const PermissionsData* permissions = extension.permissions_data();
  if (!HasFirefoxResponseFilters(extension) ||
      !permissions->HasAPIPermission(APIPermissionID::kWebRequest) ||
      !permissions->HasAPIPermission(APIPermissionID::kWebRequestBlocking)) {
    return false;
  }
  if (extension.manifest_version() >= 3 &&
      !permissions->HasAPIPermission(
          APIPermissionID::kWebRequestFilterResponse)) {
    return false;
  }
  if (request.is_service_worker_script &&
      !permissions->HasAPIPermission(
          APIPermissionID::kWebRequestFilterResponseServiceWorkerScript)) {
    return false;
  }
  PermissionHelper* helper = PermissionHelper::Get(request_context);
  // Only a <webview>'s embedder sees its requests.
  return !request.is_web_view &&
         !WebRequestPermissions::HideRequest(helper, request) &&
         WebRequestPermissions::CanExtensionAccessURL(
             helper, extension.id(), request.url, request.frame_data.tab_id,
             /*crosses_incognito=*/extension_context != request_context,
             WebRequestPermissions::
                 REQUIRE_HOST_PERMISSION_FOR_URL_AND_INITIATOR,
             request.initiator,
             request.web_request_type) == PermissionsData::PageAccess::kAllowed;
}

void AddFirefoxResponseFilter(
    content::RenderFrameHost& frame,
    const std::string& request_id,
    mojo::PendingRemote<mojom::FirefoxResponseFilter> filter,
    mojo::PendingReceiver<mojom::FirefoxResponseFilterHost> host) {
  const Extension* extension =
      ExtensionWebContentsObserver::GetForWebContents(
          content::WebContents::FromRenderFrameHost(&frame))
          ->GetExtensionFromFrame(&frame, /*verify_url=*/true);
  content::BrowserContext* context = frame.GetBrowserContext();
  uint64_t id = 0;
  FirefoxResponseFilters* filters =
      extension && base::StringToUint64(request_id, &id)
          ? WebRequestAPI::GetFactoryInstance()
                ->Get(context)
                ->GetFirefoxResponseFilters(id, *extension, context)
          : nullptr;
  if (!filters) {
    Fail(std::move(filter), kInvalidRequestId);
    return;
  }
  // As in Firefox, an event page doesn't suspend while it has a filter.
  filters->Add(std::move(filter), std::move(host),
               HasFirefoxEventPage(extension)
                   ? std::make_unique<FirefoxEventPageKeepalive>(
                         context, *extension,
                         base::StrCat({"filterResponseData ", request_id}))
                   : nullptr);
}

}  // namespace extensions
