// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_CAPTIVE_PORTAL_CAPTIVE_PORTAL_API_H_
#define CHROME_BROWSER_EXTENSIONS_API_CAPTIVE_PORTAL_CAPTIVE_PORTAL_API_H_

#include <string>
#include <string_view>

#include "base/callback_list.h"
#include "base/memory/raw_ptr.h"
#include "base/scoped_observation.h"
#include "base/time/time.h"
#include "components/captive_portal/content/captive_portal_service.h"
#include "extensions/browser/browser_context_keyed_api_factory.h"
#include "extensions/browser/extension_function.h"
#include "net/base/network_change_notifier.h"
#include "services/network/public/cpp/network_connection_tracker.h"

class Profile;

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): Firefox's captivePortal
// API: whether the network wants the user to sign in first.
//
// Firefox asks its server at the start and whenever the network changes. This
// browser makes no request for the API. It only listens to Chromium's own
// checks (CaptivePortalService), which run when a page fails to load, and only
// if the user has set a server for them. So the state is "unknown" until such a
// check, and again after the network changes.
class CaptivePortalAPI
    : public BrowserContextKeyedAPI,
      public network::NetworkConnectionTracker::NetworkConnectionObserver {
 public:
  explicit CaptivePortalAPI(content::BrowserContext* context);
  CaptivePortalAPI(const CaptivePortalAPI&) = delete;
  CaptivePortalAPI& operator=(const CaptivePortalAPI&) = delete;
  ~CaptivePortalAPI() override;

  static BrowserContextKeyedAPIFactory<CaptivePortalAPI>* GetFactoryInstance();

  // Firefox's name for the state.
  std::string_view GetState() const;
  // Null before the first check.
  base::TimeTicks last_checked() const { return last_checked_; }

 private:
  friend class BrowserContextKeyedAPIFactory<CaptivePortalAPI>;

  static const char* service_name() { return "CaptivePortalAPI"; }
  static const bool kServiceIsNULLWhileTesting = true;
  static const bool kServiceRedirectedInIncognito = true;

  // network::NetworkConnectionTracker::NetworkConnectionObserver:
  void OnConnectionChanged(
      net::NetworkChangeNotifier::ConnectionType type) override;

  void OnChecked(const captive_portal::CaptivePortalService::Results& results);
  void SetState(std::string_view state);
  // Fires `event` with an object that has `value` at `key`.
  void Dispatch(const char* event,
                std::string_view key,
                std::string_view value);

  const raw_ptr<Profile> profile_;
  const raw_ptr<captive_portal::CaptivePortalService> service_;
  std::string state_;
  // Whether a check has found a portal since the browser started.
  bool was_captive_ = false;
  base::TimeTicks last_checked_;
  base::CallbackListSubscription subscription_;
  base::ScopedObservation<
      network::NetworkConnectionTracker,
      network::NetworkConnectionTracker::NetworkConnectionObserver>
      network_observation_{this};
};

template <>
void BrowserContextKeyedAPIFactory<
    CaptivePortalAPI>::DeclareFactoryDependencies();

class CaptivePortalGetStateFunction : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("captivePortal.getState", UNKNOWN)

 protected:
  ~CaptivePortalGetStateFunction() override = default;
  ResponseAction Run() override;
};

class CaptivePortalGetLastCheckedFunction : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("captivePortal.getLastChecked", UNKNOWN)

 protected:
  ~CaptivePortalGetLastCheckedFunction() override = default;
  ResponseAction Run() override;
};

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_CAPTIVE_PORTAL_CAPTIVE_PORTAL_API_H_
