// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/api/web_request/firefox_web_request_start.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "base/time/time.h"
#include "base/values.h"
#include "content/public/browser/browser_context.h"
#include "extensions/browser/api/web_request/web_request_api_helpers.h"
#include "extensions/browser/api/web_request/web_request_info.h"
#include "extensions/browser/extension_host.h"
#include "extensions/browser/extension_prefs.h"
#include "extensions/browser/extension_system.h"
#include "extensions/browser/process_map.h"
#include "extensions/common/constants.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/manifest_handlers/background_info.h"
#include "extensions/common/mojom/view_type.mojom.h"
#include "third_party/blink/public/mojom/service_worker/service_worker_database.mojom.h"

namespace extensions {

namespace {

using extension_web_request_api_helpers::ExtraInfoSpec;

// In an add-on's preferences: its blocking listeners, each a dictionary of
// the filter and, if it has extraHeaders, a true.
constexpr char kListenersPref[] = "firefox_web_request_listeners";
constexpr char kFilterKey[] = "filter";
constexpr char kExtraHeadersKey[] = "extra_headers";

// How long all requests together may wait. A background page loads in about
// 0.1 s; every restored tab waits for one that is slow or broken.
constexpr base::TimeDelta kMaxWait = base::Seconds(1);

}  // namespace

FirefoxWebRequestStart::FirefoxWebRequestStart(content::BrowserContext* context,
                                               WebRequestEventRouter* router)
    : context_(context), router_(router) {
  registry_observation_.Observe(ExtensionRegistry::Get(context));
  host_observation_.Observe(ExtensionHostRegistry::Get(context));
}

FirefoxWebRequestStart::~FirefoxWebRequestStart() = default;

bool FirefoxWebRequestStart::Hold(content::BrowserContext* context,
                                  const WebRequestInfo& request) {
  // A redirected request comes again.
  held_.erase(request.id);
  if (!Matches(context, request, /*only_extra_headers=*/false)) {
    return false;
  }
  held_.insert(request.id);
  if (!timeout_.IsRunning()) {
    timeout_.Start(FROM_HERE, kMaxWait, this,
                   &FirefoxWebRequestStart::OnTimeout);
  }
  return true;
}

bool FirefoxWebRequestStart::HasExtraHeaders(
    content::BrowserContext* context,
    const WebRequestInfo* request) const {
  if (request) {
    return Matches(context, *request, /*only_extra_headers=*/true);
  }
  return std::ranges::any_of(starting_, [](const auto& add_on) {
    return std::ranges::any_of(add_on.second, [](const auto& listener) {
      return listener->HasExtraHeaders();
    });
  });
}

void FirefoxWebRequestStart::OnExtensionLoaded(content::BrowserContext* context,
                                               const Extension* extension) {
  // The installed extensions load before the system is ready. One that loads
  // later was just installed, enabled or reloaded, and holds no requests.
  if (!HasFirefoxResponseFilters(*extension) ||
      !BackgroundInfo::HasPersistentBackgroundPage(extension) ||
      ExtensionSystem::Get(context_)->is_ready()) {
    return;
  }
  const base::ListValue* remembered =
      ExtensionPrefs::Get(context_)->ReadPrefAsList(extension->id(),
                                                    kListenersPref);
  if (!remembered) {
    return;
  }
  WebRequestEventRouter::Listeners listeners;
  for (const base::Value& value : *remembered) {
    const base::DictValue* dict = value.GetIfDict();
    const base::DictValue* filter = dict ? dict->FindDict(kFilterKey) : nullptr;
    // No process and no worker: ListenerMatchesRequest() then never matches a
    // request of an extension's process.
    auto listener = std::make_unique<WebRequestEventRouter::EventListener>(
        WebRequestEventRouter::EventListener::ID(
            context_, extension->id(), std::string(), content::ChildProcessId(),
            /*web_view_instance_id=*/0, kMainThreadId,
            blink::mojom::kInvalidServiceWorkerVersionId));
    std::string error;
    if (!filter || !listener->filter.InitFromValue(*filter, &error)) {
      continue;
    }
    listener->firefox_add_on = IsFirefoxAddOn(*extension);
    listener->extra_info_spec = ExtraInfoSpec::BLOCKING;
    if (dict->FindBool(kExtraHeadersKey).value_or(false)) {
      listener->extra_info_spec |= ExtraInfoSpec::EXTRA_HEADERS;
    }
    listeners.push_back(std::move(listener));
  }
  if (!listeners.empty()) {
    starting_[extension->id()] = std::move(listeners);
  }
}

void FirefoxWebRequestStart::OnExtensionUnloaded(
    content::BrowserContext* context,
    const Extension* extension,
    UnloadedExtensionReason reason) {
  Started(extension->id());
}

void FirefoxWebRequestStart::OnExtensionHostCompletedFirstLoad(
    content::BrowserContext* context,
    ExtensionHost* host) {
  // An add-on in split incognito mode has a second page, in the incognito
  // profile.
  if (context != context_ ||
      host->extension_host_type() !=
          mojom::ViewType::kExtensionBackgroundPage ||
      !host->extension() || !HasFirefoxResponseFilters(*host->extension())) {
    return;
  }
  Remember(host->extension_id());
  Started(host->extension_id());
}

void FirefoxWebRequestStart::Remember(const ExtensionId& extension_id) {
  base::ListValue listeners;
  auto data = router_->data_.find(router_->GetBrowserContextID(context_));
  if (data != router_->data_.end()) {
    for (const auto& [event_name, event_listeners] :
         data->second.active_listeners) {
      for (const auto& listener : event_listeners) {
        // The IDs of tabs and windows mean others after a restart.
        if (listener->id.extension_id != extension_id ||
            !listener->IsBlocking() || listener->id.web_view_instance_id != 0 ||
            listener->filter.tab_id != -1 || listener->filter.window_id != -1) {
          continue;
        }
        base::DictValue dict;
        dict.Set(kFilterKey, listener->filter.ToValue());
        if (listener->HasExtraHeaders()) {
          dict.Set(kExtraHeadersKey, true);
        }
        if (!listeners.contains(dict)) {
          listeners.Append(std::move(dict));
        }
      }
    }
  }
  ExtensionPrefs* prefs = ExtensionPrefs::Get(context_);
  const base::ListValue* remembered =
      prefs->ReadPrefAsList(extension_id, kListenersPref);
  if (remembered ? *remembered == listeners : listeners.empty()) {
    return;
  }
  std::optional<base::Value> value;
  if (!listeners.empty()) {
    value = base::Value(std::move(listeners));
  }
  prefs->UpdateExtensionPref(extension_id, kListenersPref, std::move(value));
}

void FirefoxWebRequestStart::Started(const ExtensionId& extension_id) {
  if (starting_.erase(extension_id)) {
    EndHolds();
  }
}

void FirefoxWebRequestStart::OnTimeout() {
  starting_.clear();
  EndHolds();
}

void FirefoxWebRequestStart::EndHolds() {
  if (!starting()) {
    timeout_.Stop();
  }
  // A request that another add-on must see too comes back through Hold().
  std::set<uint64_t> held;
  held.swap(held_);
  for (uint64_t request_id : held) {
    router_->EndFirefoxHold(request_id);
  }
}

bool FirefoxWebRequestStart::Matches(content::BrowserContext* context,
                                     const WebRequestInfo& request,
                                     bool only_extra_headers) const {
  // Not the add-ons' own files, which their pages need to load.
  if (!request.url.SchemeIsHTTPOrHTTPS() && !request.url.SchemeIsWSOrWSS()) {
    return false;
  }
  const bool from_extension =
      request.global_id.child_id &&
      ProcessMap::Get(context)->GetEnabledExtensionByProcessID(
          request.global_id.child_id);
  for (const auto& [id, listeners] : starting_) {
    // A frame in the background page is loaded by another process, and the
    // page would wait for itself.
    if (request.initiator && request.initiator->scheme() == kExtensionScheme &&
        request.initiator->host() == id) {
      continue;
    }
    for (const auto& listener : listeners) {
      if ((!only_extra_headers || listener->HasExtraHeaders()) &&
          WebRequestEventRouter::ListenerMatchesRequest(
              *listener, request, *context_, from_extension,
              /*crosses_incognito=*/context != context_)) {
        return true;
      }
    }
  }
  return false;
}

}  // namespace extensions
