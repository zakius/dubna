// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/captive_portal/captive_portal_api.h"

#include <memory>
#include <utility>

#include "base/functional/bind.h"
#include "base/memory/scoped_refptr.h"
#include "base/no_destructor.h"
#include "base/values.h"
#include "chrome/browser/captive_portal/captive_portal_service_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "components/captive_portal/core/captive_portal_types.h"
#include "content/public/browser/network_service_instance.h"
#include "extensions/browser/event_router.h"
#include "extensions/browser/event_router_factory.h"
#include "extensions/browser/extensions_browser_client.h"

namespace extensions {

namespace {

constexpr char kOnStateChanged[] = "captivePortal.onStateChanged";
constexpr char kOnConnectivityAvailable[] =
    "captivePortal.onConnectivityAvailable";

constexpr std::string_view kUnknown = "unknown";
constexpr std::string_view kNotCaptive = "not_captive";
constexpr std::string_view kUnlockedPortal = "unlocked_portal";
constexpr std::string_view kLockedPortal = "locked_portal";

}  // namespace

CaptivePortalAPI::CaptivePortalAPI(content::BrowserContext* context)
    : profile_(Profile::FromBrowserContext(context)),
      service_(CaptivePortalServiceFactory::GetForProfile(profile_)),
      state_(kUnknown),
      subscription_(service_->RegisterCallback(
          base::BindRepeating(&CaptivePortalAPI::OnChecked,
                              base::Unretained(this)))) {
  network_observation_.Observe(content::GetNetworkConnectionTracker());
}

CaptivePortalAPI::~CaptivePortalAPI() = default;

// static
BrowserContextKeyedAPIFactory<CaptivePortalAPI>*
CaptivePortalAPI::GetFactoryInstance() {
  static base::NoDestructor<BrowserContextKeyedAPIFactory<CaptivePortalAPI>>
      factory;
  return factory.get();
}

std::string_view CaptivePortalAPI::GetState() const {
  // Once the user turns the checks off, nothing updates the last state.
  return service_->enabled() ? std::string_view(state_) : kUnknown;
}

void CaptivePortalAPI::OnConnectionChanged(
    net::NetworkChangeNotifier::ConnectionType type) {
  SetState(kUnknown);
}

void CaptivePortalAPI::OnChecked(
    const captive_portal::CaptivePortalService::Results& results) {
  // The service then claims a connection without a check.
  if (!service_->enabled()) {
    return;
  }
  last_checked_ = base::TimeTicks::Now();
  // As in Firefox, a check without an answer leaves the state, and a network
  // without a portal is "unlocked_portal" once there was one.
  if (results.result == captive_portal::RESULT_BEHIND_CAPTIVE_PORTAL) {
    was_captive_ = true;
    SetState(kLockedPortal);
  } else if (results.result == captive_portal::RESULT_INTERNET_CONNECTED) {
    SetState(was_captive_ ? kUnlockedPortal : kNotCaptive);
    Dispatch(kOnConnectivityAvailable, "status",
             was_captive_ ? "captive" : "clear");
  }
}

void CaptivePortalAPI::SetState(std::string_view state) {
  if (state_ == state) {
    return;
  }
  state_ = state;
  Dispatch(kOnStateChanged, "state", state);
}

void CaptivePortalAPI::Dispatch(const char* event,
                                std::string_view key,
                                std::string_view value) {
  base::ListValue args;
  args.Append(base::DictValue().Set(key, value));
  EventRouter::Get(profile_)->BroadcastEvent(std::make_unique<Event>(
      events::FOR_TEST, event,
      base::MakeRefCounted<EventArgs>(std::move(args))));
}

template <>
void BrowserContextKeyedAPIFactory<
    CaptivePortalAPI>::DeclareFactoryDependencies() {
  DependsOn(ExtensionsBrowserClient::Get()->GetExtensionSystemFactory());
  DependsOn(EventRouterFactory::GetInstance());
  DependsOn(CaptivePortalServiceFactory::GetInstance());
}

ExtensionFunction::ResponseAction CaptivePortalGetStateFunction::Run() {
  return RespondNow(WithArguments(CaptivePortalAPI::GetFactoryInstance()
                                      ->Get(browser_context())
                                      ->GetState()));
}

ExtensionFunction::ResponseAction CaptivePortalGetLastCheckedFunction::Run() {
  // Before the first check this is the time since TimeTicks' start, as with
  // Firefox's TimeStamp.
  const base::TimeDelta since =
      base::TimeTicks::Now() - CaptivePortalAPI::GetFactoryInstance()
                                   ->Get(browser_context())
                                   ->last_checked();
  return RespondNow(WithArguments(static_cast<double>(since.InMilliseconds())));
}

}  // namespace extensions
