// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/api/cookies/firefox_cookie_stores.h"

#include <optional>
#include <set>
#include <utility>

#include "base/functional/bind.h"
#include "base/memory/scoped_refptr.h"
#include "base/no_destructor.h"
#include "base/time/time.h"
#include "base/values.h"
#include "components/prefs/pref_service.h"
#include "components/user_prefs/user_prefs.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/containers_partition.h"
#include "content/public/browser/render_process_host.h"
#include "content/public/browser/security_principal.h"
#include "content/public/browser/site_instance.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/storage_partition_config.h"
#include "content/public/browser/web_contents.h"
#include "extensions/browser/api/cookies/cookies_api_delegate.h"
#include "extensions/browser/api/cookies/firefox_cookies.h"
#include "extensions/browser/api/extensions_api_client.h"
#include "extensions/browser/extension_function.h"
#include "extensions/browser/extensions_browser_client.h"
#include "extensions/browser/firefox_content_script_stores.h"
#include "extensions/browser/firefox_private_page.h"
#include "extensions/common/error_utils.h"
#include "extensions/common/event_args.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/firefox_cookie_store.h"
#include "mojo/public/cpp/bindings/receiver.h"
#include "net/cookies/canonical_cookie.h"

namespace extensions::firefox_cookie_stores {

namespace {

// Firefox's messages.
constexpr char kInvalidStoreError[] = "Invalid cookie store id: \"*\"";
constexpr char kPrivateStoreError[] =
    "Extension disallowed access to the private cookies storeId.";

void (*g_mark_used)(content::BrowserContext* context,
                    std::string_view id) = nullptr;

// Every ContainerListeners, which ParseStore() tells of the partitions it
// loads, so that they hear of the change it makes there.
std::set<ContainerListeners*>& AllListeners() {
  static base::NoDestructor<std::set<ContainerListeners*>> listeners;
  return *listeners;
}

// The cookie store of pages in the storage partition `config` of `context`,
// as Firefox's cookieStoreId.
std::string StoreIdOf(content::BrowserContext* context,
                      const content::StoragePartitionConfig& config) {
  if (context->IsOffTheRecord()) {
    return kFirefoxPrivateCookieStore;
  }
  if (content::IsContainersPartition(config)) {
    return FirefoxContainerStoreId(config.partition_name());
  }
  return kFirefoxDefaultCookieStore;
}

bool WillDispatchToFirefoxAddOn(
    const scoped_refptr<const EventArgs>& firefox_args,
    const net::CanonicalCookie& cookie,
    content::BrowserContext* context,
    mojom::ContextType target_context,
    const Extension* extension,
    const base::DictValue* listener_filter,
    std::optional<base::ListValue>& event_args_out,
    mojom::EventFilteringInfoPtr& event_filtering_info_out,
    bool* dispatch_separate_event_out) {
  if (!extension || !IsFirefoxAddOn(*extension) ||
      !firefox_cookies::MayAccess(*extension, cookie)) {
    return false;
  }
  event_args_out = firefox_args->data.Clone();
  return true;
}

bool WillDispatchToOtherExtension(
    content::BrowserContext* context,
    mojom::ContextType target_context,
    const Extension* extension,
    const base::DictValue* listener_filter,
    std::optional<base::ListValue>& event_args_out,
    mojom::EventFilteringInfoPtr& event_filtering_info_out,
    bool* dispatch_separate_event_out) {
  return !extension || !IsFirefoxAddOn(*extension);
}

// Chromium's policy_prefs::kIncognitoModeAvailability, which is
// IncognitoModeAvailability::kDisabled (1) when policy turns private windows
// off.
bool PrivateWindowsDisabled(content::BrowserContext* context) {
  return user_prefs::UserPrefs::Get(context)->GetInteger(
             "incognito.mode_availability") == 1;
}

}  // namespace

network::mojom::CookieManager* ParseStore(ExtensionFunction& function,
                                          bool refuse_unknown,
                                          std::string& store_id,
                                          std::string& error) {
  content::BrowserContext* context = function.browser_context();
  ExtensionsBrowserClient* client = ExtensionsBrowserClient::Get();
  if (store_id.empty()) {
    store_id = context->IsOffTheRecord() ||
                       IsFirefoxPrivatePage(function.render_frame_host())
                   ? kFirefoxPrivateCookieStore
                   : kFirefoxDefaultCookieStore;
  }
  content::BrowserContext* original = client->GetOriginalContext(context);
  content::StoragePartition* partition = nullptr;
  if (store_id == kFirefoxDefaultCookieStore) {
    partition = original->GetDefaultStoragePartition();
  } else if (store_id == kFirefoxPrivateCookieStore) {
    if (!context->IsOffTheRecord() &&
        !function.include_incognito_information()) {
      error = kPrivateStoreError;
      return nullptr;
    }
    content::BrowserContext* off_the_record = context;
    if (!context->IsOffTheRecord()) {
      // Getting the private profile starts it if no private window has, but
      // not where policy turns private windows off: there is no such store.
      off_the_record = nullptr;
      if (client->HasOffTheRecordContext(original) ||
          !PrivateWindowsDisabled(original)) {
        off_the_record = client->GetOffTheRecordContext(original);
      }
    }
    if (off_the_record) {
      partition = off_the_record->GetDefaultStoragePartition();
    }
  } else if (std::optional<std::string> container =
                 firefox_content_scripts::FindContainer(original, store_id)) {
    if (g_mark_used) {
      g_mark_used(original, *container);
    }
    partition =
        original->GetStoragePartition(content::StoragePartitionConfig::Create(
            original, content::kContainersPartitionDomain, *container,
            /*in_memory=*/false));
    for (ContainerListeners* listeners : AllListeners()) {
      if (listeners->context() == original) {
        listeners->ListenToLoaded();
      }
    }
  }
  if (!partition) {
    if (refuse_unknown) {
      error = ErrorUtils::FormatErrorMessage(kInvalidStoreError, store_id);
    }
    return nullptr;
  }
  return partition->GetCookieManagerForBrowserProcess();
}

std::vector<api::cookies::CookieStore> GetAll(content::BrowserContext* context,
                                              bool include_incognito) {
  std::vector<api::cookies::CookieStore> stores;
  for (const CookiesApiDelegate::CookieStoreContext& store_context :
       ExtensionsAPIClient::Get()
           ->GetCookiesApiDelegate()
           ->GetCookieStoreContexts(*context, include_incognito)) {
    for (int tab_id : store_context.tab_ids) {
      content::WebContents* contents = nullptr;
      if (!ExtensionsBrowserClient::Get()->IsValidTabId(
              context, tab_id, include_incognito, &contents) ||
          !contents) {
        continue;
      }
      std::string id = StoreIdOf(contents->GetBrowserContext(),
                                 contents->GetSiteInstance()
                                     ->GetSecurityPrincipal()
                                     .GetStoragePartitionConfig());
      api::cookies::CookieStore* store = nullptr;
      for (api::cookies::CookieStore& listed : stores) {
        if (listed.id == id) {
          store = &listed;
        }
      }
      if (!store) {
        store = &stores.emplace_back();
        store->incognito = id == kFirefoxPrivateCookieStore;
        store->id = std::move(id);
      }
      store->tab_ids.push_back(tab_id);
    }
  }
  return stores;
}

Event::WillDispatchCallback ForFirefoxAddOns(
    const base::ListValue& args,
    const net::CookieChangeInfo& change,
    content::BrowserContext* context,
    const std::string& container_id) {
  auto firefox_args = base::MakeRefCounted<EventArgs>(args.Clone());
  base::DictValue& info = firefox_args->data[0].GetDict();
  if (base::DictValue* cookie = info.FindDict("cookie")) {
    cookie->Set(
        "storeId",
        container_id.empty()
            ? StoreIdOf(context,
                        content::StoragePartitionConfig::CreateDefault(context))
            : FirefoxContainerStoreId(container_id));
    firefox_cookies::WriteFirefoxPartitionKey(*cookie);
  }
  if (change.cause == net::CookieChangeCause::OVERWRITE &&
      change.cookie.IsExpired(base::Time::Now())) {
    // To Firefox, the old cookie expired before the new one came.
    info.Set("cause", "expired");
  } else if (change.cause == net::CookieChangeCause::EXPIRED_OVERWRITE) {
    // Firefox has no such cause: setting an expired cookie removes the old one.
    info.Set("cause", "explicit");
  }
  scoped_refptr<const EventArgs> dispatched = std::move(firefox_args);
  return base::BindRepeating(&WillDispatchToFirefoxAddOn, std::move(dispatched),
                             change.cookie);
}

Event::WillDispatchCallback ForOtherExtensions() {
  return base::BindRepeating(&WillDispatchToOtherExtension);
}

void SetMarkUsed(void (*mark_used)(content::BrowserContext* context,
                                   std::string_view id)) {
  g_mark_used = mark_used;
}

class ContainerListeners::Listener
    : public network::mojom::CookieChangeListener {
 public:
  Listener(std::string container_id, OnChange on_change)
      : container_id_(std::move(container_id)),
        on_change_(std::move(on_change)) {}

  mojo::Receiver<network::mojom::CookieChangeListener>& receiver() {
    return receiver_;
  }

  // network::mojom::CookieChangeListener:
  void OnCookieChange(const net::CookieChangeInfo& change) override {
    on_change_.Run(change, container_id_);
  }

 private:
  std::string container_id_;
  OnChange on_change_;
  mojo::Receiver<network::mojom::CookieChangeListener> receiver_{this};
};

ContainerListeners::ContainerListeners(content::BrowserContext* context,
                                       OnChange on_change)
    : context_(context), on_change_(std::move(on_change)) {
  AllListeners().insert(this);
  ListenToLoaded();
}

ContainerListeners::~ContainerListeners() {
  AllListeners().erase(this);
}

void ContainerListeners::ListenToLoaded() {
  context_->ForEachLoadedStoragePartition(
      [this](content::StoragePartition* partition) { Listen(partition); });
}

void ContainerListeners::OnRenderProcessHostCreated(
    content::RenderProcessHost* process_host) {
  if (process_host->GetBrowserContext() == context_) {
    Listen(process_host->GetStoragePartition());
  }
}

void ContainerListeners::Listen(content::StoragePartition* partition) {
  const content::StoragePartitionConfig& config = partition->GetConfig();
  if (!content::IsContainersPartition(config) ||
      listeners_.contains(config.partition_name())) {
    return;
  }
  network::mojom::CookieManager* manager =
      partition->GetCookieManagerForBrowserProcess();
  if (!manager) {
    return;
  }
  auto listener =
      std::make_unique<Listener>(config.partition_name(), on_change_);
  manager->AddGlobalChangeListener(
      listener->receiver().BindNewPipeAndPassRemote());
  listener->receiver().set_disconnect_handler(
      base::BindOnce(&ContainerListeners::OnDisconnect, base::Unretained(this),
                     config.partition_name()));
  listeners_[config.partition_name()] = std::move(listener);
}

void ContainerListeners::OnDisconnect(const std::string& container_id) {
  // The network service restarted: listen to its new cookie managers.
  listeners_.erase(container_id);
  ListenToLoaded();
}

}  // namespace extensions::firefox_cookie_stores
