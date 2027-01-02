// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_API_WEB_REQUEST_FIREFOX_RESPONSE_FILTERS_H_
#define EXTENSIONS_BROWSER_API_WEB_REQUEST_FIREFOX_RESPONSE_FILTERS_H_

#include <stdint.h>

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/functional/callback.h"
#include "base/memory/weak_ptr.h"
#include "extensions/common/mojom/firefox_response_filter.mojom.h"
#include "mojo/public/cpp/base/big_buffer.h"
#include "mojo/public/cpp/bindings/pending_receiver.h"
#include "mojo/public/cpp/bindings/pending_remote.h"
#include "mojo/public/cpp/system/data_pipe.h"
#include "net/base/net_errors.h"
#include "services/network/public/cpp/url_loader_completion_status.h"
#include "services/network/public/mojom/url_response_head.mojom-forward.h"

namespace content {
class BrowserContext;
class RenderFrameHost;
}  // namespace content

namespace extensions {

class Extension;
class FirefoxEventPageKeepalive;
struct WebRequestInfo;

// Firefox add-ons (dubna's webextensions/README.md): Firefox's
// webRequest.filterResponseData(). An add-on's filter gets a response's body
// piece by piece and writes the body that the page gets instead.
//
// This is the filters of one request, on the UI thread. The request makes it
// when an add-on asks for the first filter, so a request without one keeps
// Chromium's path. Each filter reads one data pipe and writes the next, on a
// background sequence, so the body's bytes don't pass the UI thread. As in
// Firefox, the filter that was asked for last reads the network's body, and
// the first one writes the page's.
class FirefoxResponseFilters {
 public:
  using CompletionCallback =
      base::OnceCallback<void(const network::URLLoaderCompletionStatus&)>;

  FirefoxResponseFilters();
  FirefoxResponseFilters(const FirefoxResponseFilters&) = delete;
  FirefoxResponseFilters& operator=(const FirefoxResponseFilters&) = delete;
  // Fails the filters that got no response.
  ~FirefoxResponseFilters();

  // Adds a filter. Only before Start(). `keepalive`, or null, goes once the
  // filter is done.
  void Add(mojo::PendingRemote<mojom::FirefoxResponseFilter> filter,
           mojo::PendingReceiver<mojom::FirefoxResponseFilterHost> host,
           std::unique_ptr<FirefoxEventPageKeepalive> keepalive);

  // The request is redirected: a filter is for one response, so those asked for
  // so far fail. They hear of it when the request gets its response, as in
  // Firefox.
  void OnRedirect(const WebRequestInfo& request);

  // The response starts. Puts the filters between `body` and the page, and
  // makes `head` and `cached_metadata` fit a body that may change. `complete`
  // runs when the page's body has ended, if HoldCompletion() returned true or a
  // filter ended the response itself. It may delete this object.
  void Start(network::mojom::URLResponseHead& head,
             mojo::ScopedDataPipeConsumerHandle& body,
             std::optional<mojo_base::BigBuffer>& cached_metadata,
             CompletionCallback complete);

  // The network's response ended with `status`. Returns whether the request
  // must wait for the callback of Start(), since filters still have the body.
  // When the page's body ended first, the callback has run already, and this
  // object is gone.
  bool HoldCompletion(const network::URLLoaderCompletionStatus& status);

 private:
  struct Filter {
    mojo::PendingRemote<mojom::FirefoxResponseFilter> filter;
    mojo::PendingReceiver<mojom::FirefoxResponseFilterHost> host;
    std::unique_ptr<FirefoxEventPageKeepalive> keepalive;
  };
  struct FailedFilter {
    mojo::PendingRemote<mojom::FirefoxResponseFilter> filter;
    const char* error;
  };

  void ReportRedirected();
  void OnDecoded(net::Error result);
  // `filter` wrote its last byte, of `size`. `closed`: the add-on ended the
  // response.
  void OnFilterDone(int filter, bool closed, uint64_t size);
  void MaybeComplete();

  std::vector<Filter> filters_;
  std::vector<FailedFilter> redirected_;

  // Set while filters have the body.
  CompletionCallback complete_;
  // The filters are numbered as they start. This is the last one, which writes
  // the page's body.
  int page_filter_ = 0;
  std::map<int, std::unique_ptr<FirefoxEventPageKeepalive>> keepalives_;
  bool closed_ = false;
  // Not set while the network service still decodes the body.
  std::optional<net::Error> decoded_ = net::OK;
  std::optional<uint64_t> page_body_size_;
  std::optional<network::URLLoaderCompletionStatus> network_status_;

  base::WeakPtrFactory<FirefoxResponseFilters> weak_factory_{this};
};

// Whether `extension`, whose page is in `extension_context`, may filter the
// response of `request`, a request of `request_context`: a Firefox add-on or
// the browser's own uBlock Origin (HasFirefoxResponseFilters()), with Firefox's
// permissions for it, and access to the request.
bool MayFilterFirefoxResponse(const WebRequestInfo& request,
                              content::BrowserContext* request_context,
                              const Extension& extension,
                              content::BrowserContext* extension_context);

// LocalFrameHost::AddFirefoxResponseFilter(): the add-on's page in `frame` asks
// for a filter of the request that webRequest's events call `request_id`.
void AddFirefoxResponseFilter(
    content::RenderFrameHost& frame,
    const std::string& request_id,
    mojo::PendingRemote<mojom::FirefoxResponseFilter> filter,
    mojo::PendingReceiver<mojom::FirefoxResponseFilterHost> host);

}  // namespace extensions

#endif  // EXTENSIONS_BROWSER_API_WEB_REQUEST_FIREFOX_RESPONSE_FILTERS_H_
