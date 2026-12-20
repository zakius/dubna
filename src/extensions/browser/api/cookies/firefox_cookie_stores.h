// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_API_COOKIES_FIREFOX_COOKIE_STORES_H_
#define EXTENSIONS_BROWSER_API_COOKIES_FIREFOX_COOKIE_STORES_H_

#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "content/public/browser/render_process_host_creation_observer.h"
#include "extensions/browser/event_router.h"
#include "extensions/common/api/cookies.h"
#include "net/cookies/cookie_change_dispatcher.h"
#include "services/network/public/mojom/cookie_manager.mojom.h"

namespace content {
class BrowserContext;
class StoragePartition;
}  // namespace content

// Firefox add-ons (dubna's webextensions/README.md): the cookies API on
// Firefox's cookie stores (extensions/common/firefox_cookie_store.h) instead
// of Chromium's "0" and "1": the default store, the private one, and each
// container's (//chrome/browser/containers), which is the container's storage
// partition. Other extensions keep Chromium's two stores.
namespace extensions::firefox_cookie_stores {

// The cookie manager of a Firefox add-on's store `store_id`, for a function
// that runs in `context` with `include_incognito` as its access to private
// windows. An empty `store_id` is the function's own store, which it then
// names. The private store needs no private window open, as in Firefox: its
// profile starts if it hasn't. Null when the add-on gets no cookies there,
// with `error` as Firefox's: when the add-on may not reach the private store,
// or when the store doesn't exist and `refuse_unknown` is set (cookies.set());
// else `error` stays empty, as get(), getAll() and remove() find nothing in a
// store that doesn't exist.
network::mojom::CookieManager* ParseStore(content::BrowserContext* context,
                                          bool include_incognito,
                                          bool refuse_unknown,
                                          std::string& store_id,
                                          std::string& error);

// cookies.getAllCookieStores() for a Firefox add-on: a store for each
// cookieStoreId of the open tabs it can see, in the tabs' order, as Firefox
// lists them.
std::vector<api::cookies::CookieStore> GetAll(content::BrowserContext* context,
                                              bool include_incognito);

// The dispatch callbacks of cookies.onChanged's two events for a `change`.
//
// Firefox add-ons' event goes to those that may access the cookie
// (firefox_cookies.h), which no event_url can say. `args` are the arguments
// for other extensions; a Firefox add-on gets them with Firefox's storeId,
// partitionKey and cause. The change is in `context`: in the storage partition
// of container `container_id`, or in the default one if that is empty.
Event::WillDispatchCallback ForFirefoxAddOns(
    const base::ListValue& args,
    const net::CookieChangeInfo& change,
    content::BrowserContext* context,
    const std::string& container_id);
// The other event goes to every other extension as Chromium sends it.
Event::WillDispatchCallback ForOtherExtensions();

// Sets the function that records that container `id` of `context` has
// storage now (ContainersManager::MarkUsed()), so that its storage goes when
// it does. The contextualIdentities API sets it with each profile
// (contextual_identities_api.cc).
void SetMarkUsed(void (*mark_used)(content::BrowserContext* context,
                                   std::string_view id));

// Listens to the cookie changes in the storage partitions of the containers
// of `context`, a regular profile, and passes each to `on_change` with the
// container's id. A partition is heard from once it is loaded: by a page of
// the container, as a new renderer process shows, or by ParseStore().
class ContainerListeners : public content::RenderProcessHostCreationObserver {
 public:
  using OnChange =
      base::RepeatingCallback<void(const net::CookieChangeInfo& change,
                                   const std::string& container_id)>;

  ContainerListeners(content::BrowserContext* context, OnChange on_change);
  ContainerListeners(const ContainerListeners&) = delete;
  ContainerListeners& operator=(const ContainerListeners&) = delete;
  ~ContainerListeners() override;

  // Starts listening to the containers' partitions that are loaded and that
  // it doesn't listen to yet.
  void ListenToLoaded();

  // content::RenderProcessHostCreationObserver:
  void OnRenderProcessHostCreated(
      content::RenderProcessHost* process_host) override;

  content::BrowserContext* context() const { return context_; }

 private:
  class Listener;

  void Listen(content::StoragePartition* partition);
  void OnDisconnect(const std::string& container_id);

  raw_ptr<content::BrowserContext> context_;
  OnChange on_change_;
  std::map<std::string, std::unique_ptr<Listener>> listeners_;
};

}  // namespace extensions::firefox_cookie_stores

#endif  // EXTENSIONS_BROWSER_API_COOKIES_FIREFOX_COOKIE_STORES_H_
