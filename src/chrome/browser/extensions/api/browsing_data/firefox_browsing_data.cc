// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/browsing_data/firefox_browsing_data.h"

#include <algorithm>
#include <string_view>
#include <utility>

#include "base/barrier_closure.h"
#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/strings/string_util.h"
#include "chrome/browser/containers/container.h"
#include "chrome/browser/profiles/profile.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/containers_partition.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/storage_partition_config.h"
#include "extensions/browser/extension_function.h"
#include "extensions/browser/firefox_content_script_stores.h"
#include "extensions/common/error_utils.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/firefox_cookie_store.h"
#include "mojo/public/cpp/bindings/callback_helpers.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"
#include "net/cookies/canonical_cookie.h"
#include "services/network/public/mojom/cookie_manager.mojom.h"

namespace extensions {

namespace {

// Firefox's messages.
constexpr char kLocalStorageSinceError[] =
    "Firefox does not support clearing localStorage with 'since'.";
constexpr char kCookieStoreIdTypeError[] =
    "Firefox does not support clearing * with 'cookieStoreId'.";
// The data types Firefox clears by store (doRemoval() in ext-browsingData.js).
constexpr std::string_view kFirefoxStoreTypes[] = {"cookies", "indexedDB",
                                                   "localStorage"};
constexpr char kInvalidCookieStoreIdError[] = "Invalid cookieStoreId: *";

constexpr uint64_t kCookies = content::BrowsingDataRemover::DATA_TYPE_COOKIES;
constexpr uint64_t kLocalStorage =
    content::BrowsingDataRemover::DATA_TYPE_LOCAL_STORAGE;
// kFirefoxStoreTypes, as the remover's data types.
constexpr uint64_t kStoreTypes =
    kCookies | content::BrowsingDataRemover::DATA_TYPE_INDEXED_DB |
    kLocalStorage;

bool IsFirefoxAddOnFunction(const ExtensionFunction& function) {
  return function.extension() && IsFirefoxAddOn(*function.extension());
}

const std::string* CookieStoreId(const base::ListValue& args) {
  return args[0].GetDict().FindString("cookieStoreId");
}

// The data types that `function` removes, by their keys in DataTypeSet:
// remove()'s dataToRemove in `args`, or the one of a function such as
// removeCookies(), "cookies".
std::vector<std::string> RemovedDataTypes(const ExtensionFunction& function,
                                          const base::ListValue& args) {
  std::vector<std::string> types;
  if (args.size() > 1 && args[1].is_dict()) {
    for (auto [type, value] : args[1].GetDict()) {
      if (value.GetIfBool().value_or(false)) {
        types.push_back(type);
      }
    }
    return types;
  }
  std::string_view name = function.name();
  constexpr std::string_view kPrefix = "browsingData.remove";
  if (name.starts_with(kPrefix) && name.size() > kPrefix.size()) {
    std::string type(name.substr(kPrefix.size()));
    type[0] = base::ToLowerASCII(type[0]);
    types.push_back(type);
  }
  return types;
}

// The cookie manager of `profile`'s storage partition `config`: the default
// one's of the regular or the private profile, or a container's.
network::mojom::CookieManager* CookieManager(
    Profile* profile,
    const content::StoragePartitionConfig& config) {
  return profile->GetStoragePartition(config)
      ->GetCookieManagerForBrowserProcess();
}

void DeleteHostCookies(base::WeakPtr<Profile> profile,
                       content::StoragePartitionConfig config,
                       std::vector<std::string> hostnames,
                       base::Time since,
                       base::OnceClosure done,
                       const std::vector<net::CanonicalCookie>& cookies) {
  if (!profile) {
    std::move(done).Run();
    return;
  }
  std::vector<const net::CanonicalCookie*> matching;
  for (const net::CanonicalCookie& cookie : cookies) {
    std::string_view domain = cookie.Domain();
    if (domain.starts_with('.')) {
      domain.remove_prefix(1);
    }
    if (std::ranges::contains(hostnames, domain) &&
        (since.is_null() || cookie.CreationDate() >= since)) {
      matching.push_back(&cookie);
    }
  }
  base::RepeatingClosure deleted =
      base::BarrierClosure(matching.size(), std::move(done));
  for (const net::CanonicalCookie* cookie : matching) {
    // A cookie pipe that drops still counts the cookie, so that the call
    // answers.
    CookieManager(profile.get(), config)
        ->DeleteCanonicalCookie(
            *cookie, mojo::WrapCallbackWithDefaultInvokeIfNotRun(
                         base::BindOnce([](base::RepeatingClosure deleted,
                                           bool) { deleted.Run(); },
                                        deleted),
                         false));
  }
}

void GetHostCookies(Profile* profile,
                    const content::StoragePartitionConfig& config,
                    const std::vector<std::string>& hostnames,
                    base::Time since,
                    base::OnceClosure done) {
  // With no answer, as when the network service or the profile goes, no
  // cookies are deleted and the call still answers.
  CookieManager(profile, config)
      ->GetAllCookies(mojo::WrapCallbackWithDefaultInvokeIfNotRun(
          base::BindOnce(&DeleteHostCookies, profile->GetWeakPtr(), config,
                         hostnames, since, std::move(done)),
          std::vector<net::CanonicalCookie>()));
}

// Removes the cookies of `profile`'s storage partition `config` that a
// Firefox add-on's removal takes, as the default store's go: those of
// `hostnames`, or else of Chromium's `origins` in `mode`, each by its
// registrable domain, created since `since`. Runs `done` once they are gone.
void RemoveStoreCookies(Profile* profile,
                        const content::StoragePartitionConfig& config,
                        content::BrowsingDataFilterBuilder::Mode mode,
                        const std::vector<url::Origin>& origins,
                        const std::vector<std::string>& hostnames,
                        base::Time since,
                        base::OnceClosure done) {
  if (!hostnames.empty()) {
    GetHostCookies(profile, config, hostnames, since, std::move(done));
    return;
  }
  auto filter_builder = content::BrowsingDataFilterBuilder::Create(mode);
  for (const url::Origin& origin : origins) {
    std::string domain = net::registry_controlled_domains::GetDomainAndRegistry(
        origin, net::registry_controlled_domains::INCLUDE_PRIVATE_REGISTRIES);
    // An IP address or an internal hostname has none.
    filter_builder->AddRegisterableDomain(domain.empty() ? origin.host()
                                                         : domain);
  }
  network::mojom::CookieDeletionFilterPtr filter =
      filter_builder->BuildCookieDeletionFilter();
  if (!since.is_null()) {
    filter->created_after_time = since;
  }
  CookieManager(profile, config)
      ->DeleteCookies(
          std::move(filter),
          mojo::WrapCallbackWithDefaultInvokeIfNotRun(
              base::BindOnce([](base::OnceClosure done,
                                uint32_t) { std::move(done).Run(); },
                             std::move(done)),
              0u));
}

}  // namespace

std::optional<std::vector<std::string>> FirefoxHostnames(
    const Extension* extension,
    const base::DictValue& options) {
  const base::ListValue* list = options.FindList("hostnames");
  if (!extension || !IsFirefoxAddOn(*extension) || !list) {
    return std::nullopt;
  }
  std::vector<std::string> hostnames;
  for (const base::Value& hostname : *list) {
    if (hostname.is_string()) {
      hostnames.push_back(base::ToLowerASCII(hostname.GetString()));
    }
  }
  return hostnames;
}

base::ListValue FirefoxHostnameOrigins(
    const std::vector<std::string>& hostnames) {
  base::ListValue origins;
  for (const std::string& hostname : hostnames) {
    origins.Append("https://" + hostname);
    origins.Append("http://" + hostname);
  }
  return origins;
}

void RemoveFirefoxHostCookies(Profile* profile,
                              const std::vector<std::string>& hostnames,
                              base::Time since,
                              base::OnceClosure done) {
  GetHostCookies(profile,
                 content::StoragePartitionConfig::CreateDefault(profile),
                 hostnames, since, std::move(done));
}

std::string FirefoxRemovalError(const ExtensionFunction& function,
                                const base::ListValue& args,
                                uint64_t removal_mask,
                                base::Time since) {
  if (!IsFirefoxAddOnFunction(function)) {
    return std::string();
  }
  if (const std::string* store_id = CookieStoreId(args)) {
    // Firefox's order: a type it doesn't clear by store, then the store.
    std::vector<std::string> types = RemovedDataTypes(function, args);
    for (const std::string& type : types) {
      if (!std::ranges::contains(kFirefoxStoreTypes, type)) {
        return ErrorUtils::FormatErrorMessage(kCookieStoreIdTypeError, type);
      }
    }
    std::optional<std::string> container =
        ContainerOfFirefoxCookieStore(*store_id);
    bool exists = *store_id == kFirefoxDefaultCookieStore ||
                  *store_id == kFirefoxPrivateCookieStore ||
                  (container && firefox_content_scripts::HasContainer(
                                    function.browser_context(), *container));
    if (!exists) {
      return ErrorUtils::FormatErrorMessage(kInvalidCookieStoreIdError,
                                            *store_id);
    }
  }
  if (removal_mask & kLocalStorage && !since.is_null()) {
    return kLocalStorageSinceError;
  }
  return std::string();
}

void RemoveFirefoxStores(const ExtensionFunction& function,
                         const base::ListValue& args,
                         content::BrowsingDataRemover* remover,
                         content::BrowsingDataRemover::Observer* observer,
                         content::BrowsingDataFilterBuilder::Mode mode,
                         const std::vector<url::Origin>& origins,
                         const std::vector<std::string>& hostnames,
                         base::Time since,
                         uint64_t origin_type_mask,
                         uint64_t& removal_mask,
                         int& pending_tasks) {
  uint64_t types = removal_mask & kStoreTypes;
  if (!types || !IsFirefoxAddOnFunction(function)) {
    return;
  }
  const std::string* store_id = CookieStoreId(args);
  if (store_id && *store_id == kFirefoxDefaultCookieStore) {
    return;
  }
  if (store_id) {
    removal_mask &= ~kStoreTypes;
  }
  // A removal that isn't the remover's tells `observer` too, as the remover
  // does: it counts the removals that the function waits for.
  base::RepeatingClosure removed = base::BindRepeating(
      [](content::BrowsingDataRemover::Observer* observer) {
        observer->OnBrowsingDataRemoverDone(/*failed_data_types=*/0);
      },
      base::Unretained(observer));
  Profile* profile = Profile::FromBrowserContext(function.browser_context());

  // The private store's cookies, which Firefox clears for any add-on, also
  // one not allowed in private windows; none of the store's other data.
  // Without the private profile, the store has no cookies.
  bool is_private = store_id && *store_id == kFirefoxPrivateCookieStore;
  Profile* original = profile->GetOriginalProfile();
  if ((!store_id || is_private) && types & kCookies &&
      original->HasPrimaryOTRProfile()) {
    Profile* off_the_record =
        original->GetPrimaryOTRProfile(/*create_if_needed=*/false);
    pending_tasks += 1;
    RemoveStoreCookies(
        off_the_record,
        content::StoragePartitionConfig::CreateDefault(off_the_record), mode,
        origins, hostnames, since, removed);
  }
  if (is_private) {
    return;
  }

  // The container to clear, or nullopt for all of them. Only the containers
  // whose storage may be on disk: a removal loads the partition, and creates
  // it if it isn't. Not a container the user deleted, whose storage
  // ContainersManager deletes, unloaded.
  std::optional<std::string> only;
  if (store_id) {
    only = ContainerOfFirefoxCookieStore(*store_id);
  }
  std::vector<std::string> containers;
  for (auto [id, value] :
       profile->GetPrefs()->GetDict(containers::kContainersUsed)) {
    if ((!store_id || only == id) &&
        firefox_content_scripts::HasContainer(profile, id)) {
      containers.push_back(id);
    }
  }
  for (const std::string& id : containers) {
    content::StoragePartitionConfig config =
        content::StoragePartitionConfig::Create(
            profile, content::kContainersPartitionDomain, id,
            /*in_memory=*/false);
    if (types & kCookies) {
      pending_tasks += 1;
      RemoveStoreCookies(profile, config, mode, origins, hostnames, since,
                         removed);
    }
    if (uint64_t site_data = types & ~kCookies) {
      auto filter_builder = content::BrowsingDataFilterBuilder::Create(mode);
      for (const url::Origin& origin : origins) {
        filter_builder->AddOrigin(origin);
      }
      filter_builder->SetStoragePartitionConfig(config);
      pending_tasks += 1;
      remover->RemoveWithFilterAndReply(since, base::Time::Max(), site_data,
                                        origin_type_mask,
                                        std::move(filter_builder), observer);
    }
  }
}

}  // namespace extensions
