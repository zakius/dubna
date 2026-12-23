// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/firefox_amo_updater.h"

#include <stddef.h>

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/json/json_reader.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/strings/escape.h"
#include "base/strings/strcat.h"
#include "base/supports_user_data.h"
#include "base/values.h"
#include "base/version.h"
#include "chrome/browser/extensions/firefox_xpi_installer.h"
#include "chrome/browser/profiles/profile.h"
#include "components/browser_traffic/browser_traffic.h"
#include "content/public/browser/browser_task_traits.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/storage_partition.h"
#include "extensions/browser/delayed_install_manager.h"
#include "extensions/browser/extension_file_task_runner.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/browser/updater/extension_downloader_types.h"
#include "extensions/browser/updater/extension_update_data.h"
#include "extensions/common/extension.h"
#include "extensions/common/extension_set.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/firefox_gecko_id.h"
#include "extensions/common/firefox_version.h"
#include "extensions/common/manifest.h"
#include "net/base/load_flags.h"
#include "net/http/http_request_headers.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "net/url_request/redirect_info.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "services/network/public/mojom/fetch_api.mojom-shared.h"
#include "services/network/public/mojom/url_response_head.mojom.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace extensions {

namespace {

constexpr char kAmo[] = "https://addons.mozilla.org/";

// AMO's answer has the add-on's description in every language: 140 KB for
// uBlock Origin.
constexpr size_t kMaxAnswerSize = 1024 * 1024;

constexpr net::NetworkTrafficAnnotationTag kTrafficAnnotation =
    net::DefineNetworkTrafficAnnotation("firefox_add_on_updates", R"(
        semantics {
          sender: "Firefox add-on updates"
          description:
            "Asks addons.mozilla.org for the current version of an installed "
            "Firefox add-on, and downloads it when it is newer."
          trigger:
            "At the browser's start and every few hours while the Firefox "
            "add-ons row of the browser traffic settings is Automatic, and "
            "when the user updates the extensions."
          data: "The add-on's ID."
          destination: OTHER
          destination_other: "Mozilla's add-on site, addons.mozilla.org."
        }
        policy {
          cookies_allowed: NO
          setting: "The browser traffic settings: Firefox add-ons."
          policy_exception_justification: "Not implemented."
        })");

// Whether the add-on names an update server of its own, which Firefox asks
// instead of AMO. Firefox doesn't read Chromium's update_url, which some
// add-ons on AMO keep from their Chrome version.
bool HasOwnUpdateUrl(const base::DictValue& manifest) {
  return manifest.FindStringByDottedPath(
             "browser_specific_settings.gecko.update_url") ||
         manifest.FindStringByDottedPath("applications.gecko.update_url");
}

// The version that the next one has to exceed: that of an update that waits
// until the add-on is idle, or the installed one.
base::Version VersionToExceed(Profile* profile, const Extension& add_on) {
  const Extension* waiting =
      DelayedInstallManager::Get(profile)->GetPendingExtensionUpdate(
          add_on.id());
  return waiting ? waiting->version() : add_on.version();
}

// The checks in progress of a profile, which ends them with it.
class AmoUpdater : public base::SupportsUserData::Data {
 public:
  explicit AmoUpdater(Profile* profile) : profile_(profile) {}

  static AmoUpdater& Get(Profile* profile) {
    static constexpr char kKey[] = "firefox_amo_updater";
    if (!profile->GetUserData(&kKey)) {
      profile->SetUserData(&kKey, std::make_unique<AmoUpdater>(profile));
    }
    return *static_cast<AmoUpdater*>(profile->GetUserData(&kKey));
  }

  // Checks `add_on`, or joins the check of it that is in progress.
  void Check(const Extension& add_on,
             const ExtensionUpdater::CheckParams& params,
             base::OnceClosure done) {
    const auto [it, is_new] = updates_.try_emplace(add_on.id());
    Update& update = it->second;
    update.install_immediately |= params.install_immediately;
    update.callers.push_back({params.update_found_callback, std::move(done)});
    if (!is_new) {
      return;
    }
    update.gecko_id = GeckoId(*add_on.manifest()->value());
    update.version = VersionToExceed(profile_, add_on);
    Load(add_on.id(),
         GURL(base::StrCat({kAmo, "api/v5/addons/addon/",
                            base::EscapeAllExceptUnreserved(update.gecko_id),
                            "/"})))
        .DownloadToString(LoaderFactory().get(),
                          base::BindOnce(&AmoUpdater::OnAnswer,
                                         base::Unretained(this), add_on.id()),
                          kMaxAnswerSize);
  }

 private:
  struct Caller {
    UpdateFoundCallback update_found;
    base::OnceClosure done;
  };

  struct Update {
    std::string gecko_id;
    // The version to exceed, then the update's.
    base::Version version;
    bool install_immediately = false;
    std::vector<Caller> callers;
    std::unique_ptr<network::SimpleURLLoader> loader;
  };

  // The profile's, so that its proxy settings apply.
  scoped_refptr<network::SharedURLLoaderFactory> LoaderFactory() {
    return profile_->GetDefaultStoragePartition()
        ->GetURLLoaderFactoryForBrowserProcess();
  }

  // The new loader of the update of `id`. Its callbacks may use `this`, which
  // owns it.
  network::SimpleURLLoader& Load(const ExtensionId& id, const GURL& url) {
    auto request = std::make_unique<network::ResourceRequest>();
    request->url = url;
    request->credentials_mode = network::mojom::CredentialsMode::kOmit;
    request->load_flags = net::LOAD_DISABLE_CACHE;
    // Else the network service adds the user's languages.
    request->headers.SetHeader(net::HttpRequestHeaders::kAcceptLanguage,
                               "en-US,en;q=0.9");
    std::unique_ptr<network::SimpleURLLoader>& loader = updates_.at(id).loader;
    loader = network::SimpleURLLoader::Create(std::move(request),
                                              kTrafficAnnotation);
    loader->SetOnRedirectCallback(base::BindRepeating(
        &AmoUpdater::OnRedirect, base::Unretained(this), id));
    return *loader;
  }

  void OnRedirect(const ExtensionId& id,
                  const GURL& url_before_redirect,
                  const net::RedirectInfo& redirect_info,
                  const network::mojom::URLResponseHead& response_head,
                  std::vector<std::string>* removed_headers) {
    if (!url::IsSameOriginWith(redirect_info.new_url, GURL(kAmo))) {
      Finish(id);
    }
  }

  void OnAnswer(const ExtensionId& id, std::optional<std::string> body) {
    // Nothing for an add-on that AMO doesn't list, which it answers with 404
    // or 401.
    std::optional<base::DictValue> answer =
        body ? base::JSONReader::ReadDict(*body, base::JSON_PARSE_RFC)
             : std::nullopt;
    const std::string* version =
        answer ? answer->FindStringByDottedPath("current_version.version")
               : nullptr;
    const std::string* file =
        answer ? answer->FindStringByDottedPath("current_version.file.url")
               : nullptr;
    if (!version || !file) {
      Finish(id);
      return;
    }
    Update& update = updates_.at(id);
    const base::Version new_version = ParseFirefoxVersion(*version);
    if (!new_version.IsValid() || new_version <= update.version) {
      // An update from an earlier check may wait until the add-on is idle.
      DelayedInstallManager* delayed = DelayedInstallManager::Get(profile_);
      if (update.install_immediately &&
          delayed->GetPendingExtensionUpdate(id)) {
        delayed->FinishDelayedInstallationIfReady(id,
                                                  /*install_immediately=*/true);
      }
      Finish(id);
      return;
    }
    const GURL url(*file);
    if (!url::IsSameOriginWith(url, GURL(kAmo))) {
      Finish(id);
      return;
    }
    update.version = new_version;
    for (const Caller& caller : update.callers) {
      if (caller.update_found) {
        caller.update_found.Run(id, new_version);
      }
    }
    // This deletes the loader that is calling, which it allows.
    Load(id, url).DownloadToTempFile(
        LoaderFactory().get(),
        base::BindOnce(&AmoUpdater::OnDownloaded, base::Unretained(this), id));
  }

  void OnDownloaded(const ExtensionId& id, base::FilePath xpi) {
    if (xpi.empty()) {
      Finish(id);
      return;
    }
    const Update& update = updates_.at(id);
    InstallXpiUpdate(profile_, xpi, update.gecko_id, update.version,
                     update.install_immediately,
                     base::BindOnce(&AmoUpdater::OnInstalled,
                                    weak_factory_.GetWeakPtr(), id, xpi));
  }

  void OnInstalled(const ExtensionId& id, const base::FilePath& xpi) {
    GetExtensionFileTaskRunner()->PostTask(FROM_HERE,
                                           base::GetDeleteFileCallback(xpi));
    Finish(id);
  }

  void Finish(const ExtensionId& id) {
    // Out of the map first: a caller may start the next check, or let the
    // profile go.
    auto update = updates_.extract(id);
    for (Caller& caller : update.mapped().callers) {
      std::move(caller.done).Run();
    }
  }

  const raw_ptr<Profile> profile_;
  std::map<ExtensionId, Update> updates_;
  base::WeakPtrFactory<AmoUpdater> weak_factory_{this};
};

// Checks the installed Firefox add-ons with `params`.
void CheckInstalled(Profile* profile, ExtensionUpdater::CheckParams params) {
  for (const auto& extension :
       ExtensionRegistry::Get(profile)->GenerateInstalledExtensionsSet()) {
    if (IsFirefoxAddOn(*extension)) {
      params.ids.push_back(extension->id());
    }
  }
  // With no IDs, CheckNow() would check every extension.
  if (params.ids.empty()) {
    if (params.callback) {
      std::move(params.callback).Run();
    }
    return;
  }
  ExtensionUpdater::Get(profile)->CheckNow(std::move(params));
}

}  // namespace

std::set<ExtensionId> CheckFirefoxAddOns(
    Profile* profile,
    const ExtensionUpdater::CheckParams& params,
    std::set<ExtensionId>& ids,
    base::RepeatingCallback<void(const ExtensionId&)> done) {
  const PrefService* local_state = browser_traffic::GetLocalState();
  // An add-on's own runtime.requestUpdateCheck() isn't the user's request.
  const bool may_ask =
      params.fetch_priority == DownloadFetchPriority::kForeground ||
      (local_state &&
       browser_traffic::FetchesAutomatically(
           *local_state, browser_traffic::Row::kFirefoxExtensions));
  std::set<ExtensionId> checked;
  std::erase_if(ids, [&](const ExtensionId& id) {
    const Extension* extension =
        ExtensionRegistry::Get(profile)->GetInstalledExtension(id);
    if (!extension || !IsFirefoxAddOn(*extension)) {
      return false;
    }
    if (may_ask && !HasOwnUpdateUrl(*extension->manifest()->value())) {
      AmoUpdater::Get(profile).Check(*extension, params,
                                     base::BindOnce(done, id));
      checked.insert(id);
    }
    return true;
  });
  return checked;
}

void CheckFirefoxAddOnsSoon(Profile* profile) {
  content::GetUIThreadTaskRunner({base::TaskPriority::BEST_EFFORT})
      ->PostTask(FROM_HERE, base::BindOnce(
                                [](base::WeakPtr<Profile> profile) {
                                  if (profile) {
                                    CheckInstalled(
                                        profile.get(),
                                        ExtensionUpdater::CheckParams());
                                  }
                                },
                                profile->GetWeakPtr()));
}

void UpdateFirefoxAddOnsNow(Profile* profile, base::OnceClosure done) {
  ExtensionUpdater::CheckParams params;
  params.fetch_priority = DownloadFetchPriority::kForeground;
  params.install_immediately = true;
  params.callback = std::move(done);
  CheckInstalled(profile, std::move(params));
}

}  // namespace extensions
