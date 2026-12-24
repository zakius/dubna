// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/api/web_request/firefox_web_request_start.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "base/logging.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"
#include "base/values.h"
#include "content/public/browser/browser_context.h"
#include "extensions/browser/api/web_request/web_request_api_helpers.h"
#include "extensions/browser/api/web_request/web_request_info.h"
#include "extensions/browser/event_router.h"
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
// the event, the filter and, if it has extraHeaders, a true.
constexpr char kListenersPref[] = "firefox_web_request_listeners";
constexpr char kEventKey[] = "event";
constexpr char kFilterKey[] = "filter";
constexpr char kExtraHeadersKey[] = "extra_headers";

// How long all requests together may wait, and how long after its load a
// background page may still add a listener that they wait for. A page starts in
// about 0.1 s; every restored tab waits for one that is slow or broken.
constexpr base::TimeDelta kMaxWait = base::Seconds(1);

// How long after that a page on a slow machine may still add it, to be waited
// for at the next start.
constexpr base::TimeDelta kMaxLate = base::Seconds(20);

bool HoldsRequests(const Extension& extension) {
  return HasFirefoxResponseFilters(extension) &&
         BackgroundInfo::HasPersistentBackgroundPage(&extension);
}

void StoreListeners(content::BrowserContext* context,
                    const ExtensionId& extension_id,
                    base::ListValue listeners) {
  VLOG(1) << extension_id << " has " << listeners.size()
          << " listeners to wait for at the next start";
  std::optional<base::Value> value;
  if (!listeners.empty()) {
    value = base::Value(std::move(listeners));
  }
  ExtensionPrefs::Get(context)->UpdateExtensionPref(
      extension_id, kListenersPref, std::move(value));
}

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
  if (!HoldsRequests(*extension) ||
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
    const std::string* event = dict ? dict->FindString(kEventKey) : nullptr;
    if (!filter || !event) {
      continue;
    }
    // No process and no worker: ListenerMatchesRequest() then never matches a
    // request of an extension's process.
    auto listener = std::make_unique<WebRequestEventRouter::EventListener>(
        WebRequestEventRouter::EventListener::ID(
            context_, extension->id(), *event, content::ChildProcessId(),
            /*web_view_instance_id=*/0, kMainThreadId,
            blink::mojom::kInvalidServiceWorkerVersionId));
    std::string error;
    if (!listener->filter.InitFromValue(*filter, &error)) {
      continue;
    }
    listener->firefox_add_on = IsFirefoxAddOn(*extension);
    listener->extra_info_spec = ExtraInfoSpec::BLOCKING;
    if (dict->FindBool(kExtraHeadersKey).value_or(false)) {
      listener->extra_info_spec |= ExtraInfoSpec::EXTRA_HEADERS;
    }
    listeners.push_back(std::move(listener));
  }
  VLOG(1) << extension->id() << " starts: requests wait for "
          << listeners.size() << " listeners";
  if (!listeners.empty()) {
    starting_[extension->id()] = std::move(listeners);
  }
}

void FirefoxWebRequestStart::OnExtensionUnloaded(
    content::BrowserContext* context,
    const Extension* extension,
    UnloadedExtensionReason reason) {
  settling_.erase(extension->id());
  late_.erase(extension->id());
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
      !host->extension() || !HoldsRequests(*host->extension())) {
    return;
  }
  settling_[host->extension_id()].Start(
      FROM_HERE, kMaxWait,
      base::BindOnce(&FirefoxWebRequestStart::OnSettled, base::Unretained(this),
                     host->extension_id()));
}

void FirefoxWebRequestStart::OnListenerAdded(
    const WebRequestEventRouter::EventListener& listener) {
  const ExtensionId& id = listener.id.extension_id;
  const Extension* extension =
      ExtensionRegistry::Get(context_)->enabled_extensions().GetByID(id);
  if (listener.id.browser_context.get() != context_ || !extension ||
      !HoldsRequests(*extension) || !CanRemember(listener)) {
    return;
  }
  const base::DictValue added = ToDict(listener);

  // At once, not in OnSettled(): the browser may quit before.
  auto timer = settling_.find(id);
  auto late = late_.find(id);
  if (timer == settling_.end() || timer->second.IsRunning() ||
      (late != late_.end() && base::TimeTicks::Now() < late->second.until &&
       late->second.listeners.contains(added))) {
    const base::ListValue* remembered =
        ExtensionPrefs::Get(context_)->ReadPrefAsList(id, kListenersPref);
    if (!remembered || !remembered->contains(added)) {
      base::ListValue listeners =
          remembered ? remembered->Clone() : base::ListValue();
      listeners.Append(added.Clone());
      StoreListeners(context_, id, std::move(listeners));
    }
  }

  auto awaited = starting_.find(id);
  if (awaited == starting_.end() ||
      !std::erase_if(awaited->second, [&](const auto& remembered) {
        return ToDict(*remembered) == added;
      })) {
    return;
  }
  VLOG(1) << id << " added a listener; requests wait for "
          << awaited->second.size() << " more";
  if (awaited->second.empty()) {
    starting_.erase(awaited);
  }
  // Not from here, where the event's registration is under way.
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(&FirefoxWebRequestStart::EndHolds,
                                weak_factory_.GetWeakPtr()));
}

// static
bool FirefoxWebRequestStart::CanRemember(
    const WebRequestEventRouter::EventListener& listener) {
  return listener.IsBlocking() && listener.id.web_view_instance_id == 0 &&
         listener.filter.tab_id == -1 && listener.filter.window_id == -1;
}

// static
base::DictValue FirefoxWebRequestStart::ToDict(
    const WebRequestEventRouter::EventListener& listener) {
  base::DictValue dict;
  dict.Set(kEventKey,
           EventRouter::GetBaseEventName(listener.id.sub_event_name));
  dict.Set(kFilterKey, listener.filter.ToValue());
  if (listener.HasExtraHeaders()) {
    dict.Set(kExtraHeadersKey, true);
  }
  return dict;
}

void FirefoxWebRequestStart::OnSettled(const ExtensionId& extension_id) {
  Started(extension_id);

  base::ListValue listeners;
  auto data = router_->data_.find(router_->GetBrowserContextID(context_));
  if (data != router_->data_.end()) {
    for (const auto& [event_name, event_listeners] :
         data->second.active_listeners) {
      for (const auto& listener : event_listeners) {
        if (listener->id.extension_id != extension_id ||
            !CanRemember(*listener)) {
          continue;
        }
        base::DictValue dict = ToDict(*listener);
        if (!listeners.contains(dict)) {
          listeners.Append(std::move(dict));
        }
      }
    }
  }
  const base::ListValue* remembered =
      ExtensionPrefs::Get(context_)->ReadPrefAsList(extension_id,
                                                    kListenersPref);
  if (remembered) {
    base::ListValue late;
    for (const base::Value& value : *remembered) {
      const base::DictValue* dict = value.GetIfDict();
      if (dict && !listeners.contains(*dict)) {
        late.Append(dict->Clone());
      }
    }
    late_[extension_id] = Late{.until = base::TimeTicks::Now() + kMaxLate,
                               .listeners = std::move(late)};
  }
  if (remembered ? *remembered != listeners : !listeners.empty()) {
    StoreListeners(context_, extension_id, std::move(listeners));
  }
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
  // A request that must wait for another listener comes back through Hold().
  std::set<uint64_t> held;
  held.swap(held_);
  VLOG(1) << held.size() << " requests go on, or wait again";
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
