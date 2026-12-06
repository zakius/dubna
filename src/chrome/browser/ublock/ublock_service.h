// Copyright 2026 The tennessine Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef CHROME_BROWSER_UBLOCK_UBLOCK_SERVICE_H_
#define CHROME_BROWSER_UBLOCK_UBLOCK_SERVICE_H_

#include <memory>
#include <string>

#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "chrome/browser/profiles/profile_keyed_service_factory.h"
#include "components/keyed_service/core/keyed_service.h"
#include "components/prefs/pref_change_registrar.h"

class Profile;

namespace user_prefs {
class PrefRegistrySyncable;
}

namespace ublock {

// Browser traffic's "Update uBlock Origin's filter lists", for Settings and
// setup: uBlock Origin updates its lists at once, as its own Update now does,
// the way the content-blocker row routes them. It works whatever the row's Download
// setting, which is how Shut in, and a browser waiting for setup, get fresh
// lists only when the user asks. A uBO that is turned off updates them when
// it is turned on.
void RequestListsUpdate(Profile* profile);

// Whether uBO runs in the profile: it can be turned off, not removed.
bool IsOn(Profile* profile);

// Called before ComponentLoader adds uBO. A copy the user removed while uBO
// could be removed (tennessine's, which it downloaded until December 2026,
// and its built-in one for a while) comes back turned off, once: the user can
// turn it on, never remove it.
void BeforeAdd(Profile* profile);

// uBlock Origin is built in as a component, as Helium builds it
// (helium/core/ublock-install-as-component). This service, one per profile,
// reloads it when browser traffic's content-blocker row changes, setup is
// finished, or the lists are to update: uBO reads all of it from its managed
// storage when it starts (extensions/browser/api/storage/ublock/
// ublock_managed_storage.h). It forgets the last request when the row stops
// downloading automatically (on request, idle, or held for setup), and when
// the browser starts before setup is finished: the lists wait for a new one.
// It also records that uBO was installed, which BeforeAdd() reads, and turns
// a removed copy off.
class UBlockService : public KeyedService {
 public:
  explicit UBlockService(Profile* profile);
  ~UBlockService() override;

  static void RegisterProfilePrefs(user_prefs::PrefRegistrySyncable* registry);

 private:
  void OnExtensionsReady();
  void OnManagedStateChanged();

  const raw_ptr<Profile> profile_;
  PrefChangeRegistrar traffic_registrar_;
  PrefChangeRegistrar profile_registrar_;
  std::string managed_state_;
  // Whether the row downloaded automatically when last seen.
  bool automatic_ = true;
  base::WeakPtrFactory<UBlockService> weak_factory_{this};
};

class UBlockServiceFactory : public ProfileKeyedServiceFactory {
 public:
  static UBlockServiceFactory* GetInstance();

 private:
  friend base::NoDestructor<UBlockServiceFactory>;

  UBlockServiceFactory();
  ~UBlockServiceFactory() override;

  // BrowserContextKeyedServiceFactory:
  std::unique_ptr<KeyedService> BuildServiceInstanceForBrowserContext(
      content::BrowserContext* context) const override;
  bool ServiceIsCreatedWithBrowserContext() const override;
  void RegisterProfilePrefs(
      user_prefs::PrefRegistrySyncable* registry) override;
};

}  // namespace ublock

#endif  // CHROME_BROWSER_UBLOCK_UBLOCK_SERVICE_H_
