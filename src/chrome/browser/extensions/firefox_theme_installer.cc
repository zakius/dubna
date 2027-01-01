// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/firefox_theme_installer.h"

#include <stdint.h>

#include <memory>
#include <utility>

#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/memory/weak_ptr.h"
#include "chrome/browser/extensions/firefox_update_manifest.h"
#include "chrome/browser/extensions/firefox_xpi_installer.h"
#include "chrome/browser/profiles/profile.h"
#include "content/public/browser/storage_partition.h"
#include "extensions/browser/extension_file_task_runner.h"
#include "net/base/load_flags.h"
#include "net/http/http_request_headers.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "services/network/public/mojom/fetch_api.mojom-shared.h"
#include "url/gurl.h"

namespace extensions {

namespace {

using DoneCallback = base::OnceCallback<void(const std::string&)>;

// AMO's limit for an add-on's file.
constexpr int64_t kMaxXpiSize = 200 * 1024 * 1024;

constexpr net::NetworkTrafficAnnotationTag kTrafficAnnotation =
    net::DefineNetworkTrafficAnnotation("firefox_add_on_theme_install", R"(
        semantics {
          sender: "Firefox add-on themes"
          description:
            "Downloads a theme that an installed Firefox add-on asks the "
            "browser to install with management.install()."
          trigger: "The user clicks in the add-on."
          data: "None."
          destination: WEBSITE
        }
        policy {
          cookies_allowed: NO
          setting: "Removing the add-on stops it."
          policy_exception_justification: "Not implemented."
        })");

void DeleteXpi(const base::FilePath& xpi) {
  GetExtensionFileTaskRunner()->PostTask(FROM_HERE,
                                         base::GetDeleteFileCallback(xpi));
}

void Install(base::WeakPtr<Profile> profile,
             const base::FilePath& xpi,
             DoneCallback done,
             bool hash_matches) {
  if (!profile || !hash_matches) {
    DeleteXpi(xpi);
    std::move(done).Run(std::string());
    return;
  }
  InstallXpiTheme(profile.get(), xpi,
                  base::BindOnce(
                      [](const base::FilePath& xpi, DoneCallback done,
                         const std::string& gecko_id) {
                        DeleteXpi(xpi);
                        std::move(done).Run(gecko_id);
                      },
                      xpi, std::move(done)));
}

void OnDownloaded(std::unique_ptr<network::SimpleURLLoader> loader,
                  base::WeakPtr<Profile> profile,
                  const std::string& hash,
                  DoneCallback done,
                  base::FilePath xpi) {
  if (xpi.empty()) {
    std::move(done).Run(std::string());
    return;
  }
  auto install = base::BindOnce(&Install, profile, xpi, std::move(done));
  if (hash.empty()) {
    std::move(install).Run(/*hash_matches=*/true);
    return;
  }
  GetExtensionFileTaskRunner()->PostTaskAndReplyWithResult(
      FROM_HERE, base::BindOnce(&FileHasUpdateHash, xpi, hash),
      std::move(install));
}

}  // namespace

void DownloadAndInstallFirefoxTheme(Profile* profile,
                                    const GURL& url,
                                    const std::string& hash,
                                    DoneCallback done) {
  auto request = std::make_unique<network::ResourceRequest>();
  request->url = url;
  request->credentials_mode = network::mojom::CredentialsMode::kOmit;
  request->load_flags = net::LOAD_DISABLE_CACHE;
  // Else the network service adds the user's languages.
  request->headers.SetHeader(net::HttpRequestHeaders::kAcceptLanguage,
                             "en-US,en;q=0.9");
  std::unique_ptr<network::SimpleURLLoader> owned_loader =
      network::SimpleURLLoader::Create(std::move(request), kTrafficAnnotation);
  network::SimpleURLLoader* loader = owned_loader.get();
  // A private window's request goes through that window's own network context;
  // the theme installs for the whole profile, as every add-on does.
  loader->DownloadToTempFile(
      profile->GetDefaultStoragePartition()
          ->GetURLLoaderFactoryForBrowserProcess()
          .get(),
      base::BindOnce(&OnDownloaded, std::move(owned_loader),
                     profile->GetOriginalProfile()->GetWeakPtr(), hash,
                     std::move(done)),
      kMaxXpiSize);
}

}  // namespace extensions
