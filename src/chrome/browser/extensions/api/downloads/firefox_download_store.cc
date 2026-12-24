// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/downloads/firefox_download_store.h"

#include <utility>

#include "base/types/expected.h"
#include "chrome/browser/containers/containers_manager.h"
#include "chrome/browser/containers/containers_manager_factory.h"
#include "chrome/browser/containers/containers_tabs.h"
#include "chrome/browser/extensions/api/tabs/firefox_container_tab.h"
#include "chrome/browser/prefs/incognito_mode_prefs.h"
#include "chrome/browser/profiles/profile.h"
#include "components/download/public/common/download_item.h"
#include "components/download/public/common/download_url_parameters.h"
#include "components/policy/core/common/policy_pref_names.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/download_item_utils.h"
#include "content/public/browser/download_manager.h"
#include "content/public/browser/storage_partition_config.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/firefox_cookie_store.h"

namespace extensions {

bool IsFirefoxDownloadOfOtherProfile(
    const Extension* extension,
    content::BrowserContext& context,
    const api::downloads::DownloadOptions& options) {
  return extension && IsFirefoxAddOn(*extension) &&
         options.incognito.value_or(false) != context.IsOffTheRecord();
}

content::DownloadManager* FirefoxDownloadManager(
    const Extension& extension,
    content::BrowserContext& context,
    bool include_incognito,
    const api::downloads::DownloadOptions& options,
    download::DownloadUrlParameters& params,
    std::string& error) {
  Profile* profile =
      Profile::FromBrowserContext(&context)->GetOriginalProfile();
  bool incognito = options.incognito.value_or(false);
  // Policy may turn private windows off: then there is no private profile.
  if (incognito && (!include_incognito ||
                    IncognitoModePrefs::GetAvailability(profile) ==
                        policy::IncognitoModeAvailability::kDisabled)) {
    error = "private browsing access not allowed";
    return nullptr;
  }

  std::string container;
  if (options.cookie_store_id) {
    // Firefox checks a new tab's cookieStoreId and a download's with the same
    // function.
    base::expected<std::string, std::string> found = FirefoxContainerForNewTabs(
        &extension, *profile, incognito, *options.cookie_store_id);
    if (!found.has_value()) {
      error = std::move(found.error());
      return nullptr;
    }
    container = std::move(*found);
  }

  if (incognito) {
    profile = profile->GetPrimaryOTRProfile(/*create_if_needed=*/true);
  }
  auto partition = content::StoragePartitionConfig::CreateDefault(profile);
  if (!container.empty()) {
    // The cookies that the server sets go with the container.
    containers::ContainersManagerFactory::GetForProfile(profile)->MarkUsed(
        container);
    partition = containers::PartitionOf(profile, container);
  }
  content::DownloadManager* manager = profile->GetDownloadManager();
  params.set_fetch_error_body(options.allow_http_errors.value_or(false));
  params.set_partition_data(
      manager->StoragePartitionConfigToSerializedEmbedderDownloadData(
          partition));
  return manager;
}

std::string FirefoxDownloadCookieStoreId(const download::DownloadItem& item) {
  content::BrowserContext* context =
      content::DownloadItemUtils::GetBrowserContext(&item);
  if (context->IsOffTheRecord()) {
    return kFirefoxPrivateCookieStore;
  }
  std::string container = containers::ContainerIdOf(
      context->GetDownloadManager()
          ->SerializedEmbedderDownloadDataToStoragePartitionConfig(
              item.GetSerializedEmbedderDownloadData()));
  return container.empty() ? kFirefoxDefaultCookieStore
                           : FirefoxContainerStoreId(container);
}

}  // namespace extensions
