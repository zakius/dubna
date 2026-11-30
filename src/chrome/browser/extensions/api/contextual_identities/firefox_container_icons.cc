// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only
//
// The icons are Firefox's browser/components/contextualidentity/content/*.svg,
// as Firefox shows them (browser.nova.enabled):
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

#include "chrome/browser/extensions/api/contextual_identities/firefox_container_icons.h"

#include <memory>
#include <optional>
#include <string_view>
#include <utility>

#include "base/containers/fixed_flat_map.h"
#include "base/containers/span.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "mojo/public/cpp/bindings/self_owned_receiver.h"
#include "mojo/public/cpp/system/data_pipe.h"
#include "net/base/net_errors.h"
#include "net/http/http_response_headers.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/url_loader_completion_status.h"
#include "services/network/public/mojom/url_loader.mojom.h"
#include "services/network/public/mojom/url_response_head.mojom.h"
#include "url/gurl.h"

namespace extensions {

namespace {

constexpr char kResourceScheme[] = "resource";
constexpr char kSvgType[] = "image/svg+xml";

// By name, as containers::kIcons has them. Black on transparent: Firefox
// fills them with context-fill, which only it has, so an add-on that colors an
// icon uses it as a mask.
constexpr auto kIcons = base::MakeFixedFlatMap<std::string_view,
                                               std::string_view>({
    {"fingerprint",
     R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="32" height="32" viewBox="0 0 16 16"><path d="M7.389.221c2.86-.759 6.055.488 7.591 2.967 1.081 1.746 2.262 5.516-1.971 11.16l-.286.354a.73.73 0 0 1-.583.3.75.75 0 0 1-.75-.75c0-.16.061-.3.147-.423l.273-.382c3.7-4.93 2.776-8.05 1.896-9.47-1.196-1.93-3.69-2.899-5.932-2.305-2.141.568-3.54 2.457-3.74 5.053l-.004.025a.75.75 0 0 1-1.5 0l.006-.138C2.787 3.35 4.602.96 7.39.22"/> <path d="M5.666 5.977c.296-1.84 2.175-3.067 4.184-2.751 2.012.324 3.407 2.084 3.11 3.925.004.147-.223 5.437-4.986 7.79l-.001-.001a.75.75 0 0 1-.59-1.378c3.893-1.983 4.082-6.359 4.088-6.554.174-1.12-.664-2.11-1.859-2.302-1.175-.19-2.262.461-2.455 1.455v1.14a3.084 3.084 0 0 1-3.08 3.08H1.75a.75.75 0 0 1 0-1.5h2.326a1.583 1.583 0 0 0 1.58-1.58z"/> <path d="M9.25 6a.75.75 0 0 1 .75.75v.516a5.91 5.91 0 0 1-5.91 5.91H1.75a.751.751 0 0 1 0-1.502h2.34a4.41 4.41 0 0 0 4.41-4.41V6.75A.75.75 0 0 1 9.25 6"/></svg>)svg"},
    {"briefcase",
     R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="32" height="32" viewBox="0 0 16 16"><path fill-rule="evenodd" d="M8 0c.624 0 1.205.037 1.735.095 1.026.111 1.765.989 1.765 1.988v1.03q.627.042 1.277.1l.746.072.258.04A2.76 2.76 0 0 1 16 6.024v5.95c0 1.4-1.049 2.59-2.454 2.737a53.6 53.6 0 0 1-11.068.003A2.76 2.76 0 0 1 0 11.975v-5.95c0-1.4 1.049-2.59 2.454-2.737q.986-.102 2.046-.173v-1.03A2.01 2.01 0 0 1 6.292.091 16 16 0 0 1 8 0M4.1 3.26v11.586l.4.031.4.031V3.26zm7 0v11.648l.8-.062V3.26zM8 1.5c-.46 0-.98.022-1.548.083A.51.51 0 0 0 6 2.085v.953a54 54 0 0 1 4 .001v-.956c0-.233-.15-.42-.342-.48l-.085-.017A15 15 0 0 0 8 1.5" clip-rule="evenodd"/></svg>)svg"},
    {"dollar",
     R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="32" height="32" viewBox="0 0 16 16"><path fill-rule="evenodd" d="M8 0a8 8 0 1 1 0 16A8 8 0 0 1 8 0m0 3a.75.75 0 0 0-.75.75v.337c-1.097.263-2.046 1.09-2.046 2.285 0 .73.389 1.358.916 1.763.653.503 1.413.571 1.973.624.362.034.69.16.909.332.207.162.294.34.294.532 0 .331-.41.875-1.296.875-.644 0-1.086-.317-1.232-.612a.75.75 0 1 0-1.344.667c.346.697 1.035 1.172 1.826 1.357v.34a.75.75 0 0 0 1.5 0v-.343c1.096-.263 2.046-1.089 2.046-2.284 0-.744-.375-1.328-.87-1.714-.482-.377-1.095-.587-1.69-.643-.607-.057-.937-.116-1.2-.32h-.002l-.08-.069c-.175-.164-.25-.35-.25-.505 0-.33.41-.875 1.296-.875.558 0 .979.244 1.17.509a.75.75 0 0 0 1.217-.877c-.378-.525-.969-.89-1.637-1.046V3.75A.75.75 0 0 0 8 3" clip-rule="evenodd"/></svg>)svg"},
    {"cart",
     R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="32" height="32" viewBox="0 0 16 16"><path d="M6.75 13a1 1 0 1 1 0 2 1 1 0 0 1 0-2M13 13a1 1 0 1 1 0 2 1 1 0 0 1 0-2M1.824 1c1.243 0 2.336.84 2.656 2.04l.362 1.35a34 34 0 0 1 9.199-.144 2.22 2.22 0 0 1 1.571.964c.368.543.48 1.216.312 1.848l-.719 2.682a2.78 2.78 0 0 1-2.217 2.005 18.1 18.1 0 0 1-6.047 0 2.78 2.78 0 0 1-2.22-2.006L3.574 5.451l-.009-.031-.535-1.993A1.25 1.25 0 0 0 1.823 2.5H.75a.75.75 0 0 1 0-1.5z"/></svg>)svg"},
    {"vacation",
     R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="32" height="32" viewBox="0 0 16 16"><path d="M11.425 1.048c.923-.924 2.124-1.17 3.269-.346l.122.093c1.28 1.037 1.337 2.55.196 3.692l-1.567 1.568 1.263 4.717.032.14c.144.732-.014 1.265-.736 1.986h.002l-.865.866c-.617.618-1.221.498-1.6-.265a16 16 0 0 1-.854-2.061c-.193-.572-.337-1.093-.6-1.92L7.78 11.725l.21 1.719c.047.383-.01.55-.283.824l-1.253 1.255c-.453.453-.858.46-1.185-.178a12.2 12.2 0 0 1-1.16-3.463 14 14 0 0 1-.973-.212l-.495-.141a12 12 0 0 1-1.988-.807H.652c-.633-.325-.626-.73-.173-1.183L1.726 8.29l.097-.086c.255-.202.398-.243.719-.206l.005.001 1.724.211L6.476 5.9c-.697-.234-1.082-.335-1.498-.463L4.556 5.3A16 16 0 0 1 2.5 4.444c-.759-.378-.886-.981-.267-1.6l1.048-1.049c.572-.574 1.156-.73 1.94-.52l4.713 1.264z"/></svg>)svg"},
    {"gift",
     R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="32" height="32" viewBox="0 0 16 16"><path d="m8.75 15.993-.75.008q.364-.001.75-.01zm-1.5-.002a34 34 0 0 1-3.305-.233A2.76 2.76 0 0 1 1.5 13.024V9.25h5.75zm7.25-2.969a2.755 2.755 0 0 1-2.414 2.732 34 34 0 0 1-3.336.236V9.25h5.75z"/> <path fill-rule="evenodd" d="M6 0c.79 0 1.499.334 2 .866A2.74 2.74 0 0 1 10 0h.25A2.75 2.75 0 0 1 13 2.75c0 .499-.136.965-.368 1.368q.505.025 1 .055A1.996 1.996 0 0 1 15.5 6.17v1.08q0 .26-.063.5H8.75V4.3h-1.5v3.45H.564a2 2 0 0 1-.064-.5V6.172c0-1.054.824-1.937 1.88-2.001q.497-.03.987-.053A2.75 2.75 0 0 1 5.75 0zm-.25 1.5a1.25 1.25 0 1 0 0 2.5h1.5V2.75c0-.69-.56-1.25-1.25-1.25zm4.25 0c-.69 0-1.25.56-1.25 1.25V4h1.5a1.25 1.25 0 1 0 0-2.5z" clip-rule="evenodd"/></svg>)svg"},
    {"food",
     R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="32" height="32" viewBox="0 0 16 16"><path d="M8 1a.75.75 0 0 1 .75.75v4.125a3.375 3.375 0 0 1-2.625 3.29v5.085a.75.75 0 0 1-1.5 0V9.165A3.375 3.375 0 0 1 2 5.875V1.75a.75.75 0 0 1 1.5 0v4.125a1.875 1.875 0 1 0 3.75 0V1.75A.75.75 0 0 1 8 1m6.249 0a.75.75 0 0 1 .75.75v7.441a1 1 0 0 1 0 .117V14a.75.75 0 0 1-1.5 0v-4H12.25A2.25 2.25 0 0 1 10 7.75V5.249A4.25 4.25 0 0 1 14.249 1"/> <path d="M5.375 1C5.72 1 6 1.28 6 1.625V5.75a.625.625 0 1 1-1.25 0V1.625c0-.345.28-.625.625-.625"/></svg>)svg"},
    {"fruit",
     R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="32" height="32" viewBox="0 0 16 16"><path d="M10.5 4c2.577 0 4.75 1.97 4.75 4.5 0 1.187-.494 2.992-1.253 4.49-.383.757-.858 1.484-1.414 2.031-.55.542-1.256.979-2.083.979-.743 0-1.44-.169-2.062-.459a1.05 1.05 0 0 0-.876 0A4.85 4.85 0 0 1 5.5 16c-.827 0-1.532-.437-2.083-.979-.556-.547-1.03-1.274-1.414-2.03C1.244 11.491.75 9.686.75 8.5.75 5.97 2.923 4 5.5 4c.569 0 1.111.098 1.614.275l.219.068a2.64 2.64 0 0 0 1.553-.068l.19-.062A4.8 4.8 0 0 1 10.5 4M7.63.63A2.2 2.2 0 0 1 9.827.097a.5.5 0 0 1 .328.328c.234.792.032 1.627-.535 2.194s-1.403.77-2.195.535a.5.5 0 0 1-.328-.328A2.2 2.2 0 0 1 7.63.631"/></svg>)svg"},
    {"pet",
     R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="32" height="32" viewBox="0 0 16 16"><path d="M8.778.555a.75.75 0 1 1 1.446.392L10.21 1h.481c.93 0 1.799.47 2.306 1.25l.161.25h2.094a.75.75 0 0 1 .75.75v2A2.75 2.75 0 0 1 13.252 8h-.714l-.374 1.467A5.2 5.2 0 0 0 12 10.764v3.45c0 .868-.642 1.615-1.507 1.736h-.002a5.5 5.5 0 0 1-1.463.002A1.76 1.76 0 0 1 7.5 14.214v-1.668a24 24 0 0 1-2 0v1.668c0 .868-.642 1.614-1.507 1.735h-.002a5.3 5.3 0 0 1-1.463.003A1.76 1.76 0 0 1 1 14.214V7.786a2.73 2.73 0 0 1-1-2.119V3.75a.75.75 0 0 1 1.5 0v1.917c0 .795.735 1.39 1.531 1.22l.747-.172q.38-.094.773-.205l.759-.228a24 24 0 0 0 2.03-.75.24.24 0 0 0 .134-.163l.499-1.845V3.52z"/></svg>)svg"},
    {"tree",
     R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="32" height="32" viewBox="0 0 16 16"><path d="M7.078 1.66Q8 .002 8.922 1.66l2.205 4.167q.762 1.374-.515 1.548l2.698 4.148Q14.4 13.2 12.4 13.2H9.1v1.85c0 .53-.49.95-1.1.95s-1.1-.42-1.1-.95V13.2H3.6q-2 0-.91-1.677l2.697-4.148Q4.11 7.2 4.873 5.827z"/></svg>)svg"},
    {"chill",
     R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="32" height="32" viewBox="0 0 16 16"><path fill-rule="evenodd" d="M8 2.5c1.663 0 3.516.077 5.523.286l.258.04A2.76 2.76 0 0 1 16 5.525v4.712a2.755 2.755 0 0 1-2.654 2.752v.001q-.23.01-.471.01a12 12 0 0 1-1.687-.117 2.77 2.77 0 0 1-1.735-.967l-1.26-1.514a.25.25 0 0 0-.384 0h-.001l-1.261 1.511a2.75 2.75 0 0 1-1.47.919l-.252.048a12 12 0 0 1-2.214.108C1.137 12.927.001 11.693 0 10.242V5.525c0-1.4 1.049-2.59 2.454-2.737A54 54 0 0 1 8 2.5m-3.625 3a.75.75 0 0 0 0 1.5h7.25a.75.75 0 0 0 0-1.5z" clip-rule="evenodd"/></svg>)svg"},
    {"circle",
     R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="32" height="32" viewBox="0 0 16 16"><path d="M8 0a8 8 0 1 1 0 16A8 8 0 0 1 8 0"/></svg>)svg"},
    {"fence",
     R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="32" height="32" viewBox="0 0 16 16"><path d="M11.857 2.067a.75.75 0 0 1 .72.054l2.08 1.348a.75.75 0 0 1 .342.629v8.859a2 2 0 0 1-1.815 1.995 11 11 0 0 1-2.076-.004 2 2 0 0 1-.278-.049v-4.3h-1.5v4.297a2 2 0 0 1-.313.056 11 11 0 0 1-2.076-.004 2 2 0 0 1-.271-.048v-4.3h-1.5v4.295a2 2 0 0 1-.32.057 11 11 0 0 1-2.075-.004C1.741 14.846 1 13.955 1 12.96V4.1c0-.255.13-.491.343-.63l2.086-1.35.095-.053a.75.75 0 0 1 .72.054l1.674 1.084-.748-.484V8.5h1.5V2.719l-.752.486L7.595 2.12l.095-.053a.75.75 0 0 1 .72.054l.92.596V8.5h1.5V2.723l-.746.482 1.678-1.085z"/></svg>)svg"},
    {"robot",
     R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="32" height="32" viewBox="0 0 16 16"><path d="M8 .25a1.15 1.15 0 1 1 0 2.3 1.15 1.15 0 0 1 0-2.3M7.35 2.2h1.3v2h-1.3z"/> <path fill-rule="evenodd" d="M4.5 4h7a3 3 0 0 1 3 3v4.5a3 3 0 0 1-3 3h-7a3 3 0 0 1-3-3V7a3 3 0 0 1 3-3M5.2 6.3a1.5 1.5 0 1 0 0 3 1.5 1.5 0 0 0 0-3m5.6 0a1.5 1.5 0 1 0 0 3 1.5 1.5 0 0 0 0-3m-4.6 4.7a.7.7 0 0 0 0 1.4h3.6a.7.7 0 0 0 0-1.4z" clip-rule="evenodd"/></svg>)svg"},
});

// The icon at `url`, one of Firefox's container icon URLs.
std::optional<std::string_view> IconAt(const GURL& url) {
  std::string_view spec = url.possibly_invalid_spec();
  if (!spec.starts_with(kFirefoxContainerIconUrlPrefix) ||
      !spec.ends_with(".svg")) {
    return std::nullopt;
  }
  spec.remove_prefix(std::string_view(kFirefoxContainerIconUrlPrefix).size());
  spec.remove_suffix(std::string_view(".svg").size());
  auto it = kIcons.find(spec);
  if (it == kIcons.end()) {
    return std::nullopt;
  }
  return it->second;
}

class IconLoaderFactory : public network::mojom::URLLoaderFactory {
 public:
  static mojo::PendingRemote<network::mojom::URLLoaderFactory> Create() {
    mojo::PendingRemote<network::mojom::URLLoaderFactory> remote;
    mojo::MakeSelfOwnedReceiver(std::make_unique<IconLoaderFactory>(),
                                remote.InitWithNewPipeAndPassReceiver());
    return remote;
  }

  // network::mojom::URLLoaderFactory:
  void CreateLoaderAndStart(
      mojo::PendingReceiver<network::mojom::URLLoader> loader,
      int32_t request_id,
      uint32_t options,
      const network::ResourceRequest& request,
      mojo::PendingRemote<network::mojom::URLLoaderClient> pending_client,
      const net::MutableNetworkTrafficAnnotationTag& traffic_annotation)
      override {
    mojo::Remote<network::mojom::URLLoaderClient> client(
        std::move(pending_client));
    std::optional<std::string_view> icon = IconAt(request.url);
    if (!icon) {
      client->OnComplete(
          network::URLLoaderCompletionStatus(net::ERR_FILE_NOT_FOUND));
      return;
    }
    mojo::ScopedDataPipeProducerHandle producer;
    mojo::ScopedDataPipeConsumerHandle consumer;
    if (mojo::CreateDataPipe(icon->size(), producer, consumer) !=
            MOJO_RESULT_OK ||
        producer->WriteAllData(base::as_byte_span(*icon)) != MOJO_RESULT_OK) {
      client->OnComplete(network::URLLoaderCompletionStatus(net::ERR_FAILED));
      return;
    }
    auto head = network::mojom::URLResponseHead::New();
    head->mime_type = kSvgType;
    head->headers = net::HttpResponseHeaders::Builder({1, 1}, "200 OK")
                        .AddHeader("Content-Type", kSvgType)
                        .Build();
    head->content_length = icon->size();
    client->OnReceiveResponse(std::move(head), std::move(consumer),
                              /*cached_metadata=*/std::nullopt);
    client->OnComplete(network::URLLoaderCompletionStatus(net::OK));
  }

  void Clone(mojo::PendingReceiver<network::mojom::URLLoaderFactory> receiver)
      override {
    mojo::MakeSelfOwnedReceiver(std::make_unique<IconLoaderFactory>(),
                                std::move(receiver));
  }
};

}  // namespace

void AddFirefoxContainerIcons(
    const Extension& extension,
    std::map<std::string,
             mojo::PendingRemote<network::mojom::URLLoaderFactory>>&
        factories) {
  if (IsFirefoxAddOn(extension)) {
    factories.emplace(kResourceScheme, IconLoaderFactory::Create());
  }
}

}  // namespace extensions
