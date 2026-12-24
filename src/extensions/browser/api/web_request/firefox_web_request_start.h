// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_API_WEB_REQUEST_FIREFOX_WEB_REQUEST_START_H_
#define EXTENSIONS_BROWSER_API_WEB_REQUEST_FIREFOX_WEB_REQUEST_START_H_

#include <stdint.h>

#include <map>
#include <set>

#include "base/memory/raw_ptr.h"
#include "base/scoped_observation.h"
#include "base/timer/timer.h"
#include "extensions/browser/api/web_request/extension_web_request_event_router.h"
#include "extensions/browser/extension_host_registry.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/browser/extension_registry_observer.h"
#include "extensions/common/extension_id.h"

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md), and the browser's own
// uBlock Origin (HasFirefoxResponseFilters()): the profile remembers the
// blocking webRequest listeners that an add-on's background page added while
// it loaded. When the browser starts, a request that matches one of them waits
// in WebRequestEventRouter::OnBeforeRequest() until that page has loaded, and
// then goes to the listeners the page added, as in Firefox (its primed
// listeners). A listener of a later event, such as onHeadersReceived, holds
// its requests there too, since that event comes after.
//
// As in Firefox, a listener that the page adds only later isn't waited for.
// An add-on with webRequest always has a persistent page
// (firefox_background.h), or a service worker, whose listeners Chromium
// remembers itself.
class FirefoxWebRequestStart : public ExtensionRegistryObserver,
                               public ExtensionHostRegistry::Observer {
 public:
  // `context` is the regular profile, `router` its own, which owns this.
  FirefoxWebRequestStart(content::BrowserContext* context,
                         WebRequestEventRouter* router);
  FirefoxWebRequestStart(const FirefoxWebRequestStart&) = delete;
  FirefoxWebRequestStart& operator=(const FirefoxWebRequestStart&) = delete;
  ~FirefoxWebRequestStart() override;

  // Whether an add-on with remembered listeners is starting. The only check
  // that a request costs once the browser has started.
  bool starting() const { return !starting_.empty(); }

  // Whether `request` of `context`, the profile or its incognito one, must
  // wait. WebRequestEventRouter::EndFirefoxHold() then gets its ID when it
  // may go on.
  bool Hold(content::BrowserContext* context, const WebRequestInfo& request);

  // Whether a listener that is awaited, for `request` unless that is null, has
  // extraHeaders: a request settles that before it waits.
  bool HasExtraHeaders(content::BrowserContext* context,
                       const WebRequestInfo* request) const;

 private:
  // ExtensionRegistryObserver:
  void OnExtensionLoaded(content::BrowserContext* context,
                         const Extension* extension) override;
  void OnExtensionUnloaded(content::BrowserContext* context,
                           const Extension* extension,
                           UnloadedExtensionReason reason) override;

  // ExtensionHostRegistry::Observer:
  void OnExtensionHostCompletedFirstLoad(content::BrowserContext* context,
                                         ExtensionHost* host) override;

  // Remembers the blocking listeners that `extension_id` has now.
  void Remember(const ExtensionId& extension_id);

  // Requests no longer wait for `extension_id`.
  void Started(const ExtensionId& extension_id);
  void OnTimeout();
  void EndHolds();

  bool Matches(content::BrowserContext* context,
               const WebRequestInfo& request,
               bool only_extra_headers) const;

  const raw_ptr<content::BrowserContext> context_;
  const raw_ptr<WebRequestEventRouter> router_;

  // The remembered listeners of the add-ons whose background pages haven't
  // loaded yet since the browser started.
  std::map<ExtensionId, WebRequestEventRouter::Listeners> starting_;
  // The IDs of the requests that wait. Some may be gone.
  std::set<uint64_t> held_;
  // Runs from the first request that waits.
  base::OneShotTimer timeout_;

  base::ScopedObservation<ExtensionRegistry, ExtensionRegistryObserver>
      registry_observation_{this};
  base::ScopedObservation<ExtensionHostRegistry,
                          ExtensionHostRegistry::Observer>
      host_observation_{this};
};

}  // namespace extensions

#endif  // EXTENSIONS_BROWSER_API_WEB_REQUEST_FIREFOX_WEB_REQUEST_START_H_
