// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/containers/containers_manager_factory.h"

#include "chrome/browser/containers/containers_manager.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/sessions/tab_restore_service_factory.h"

namespace containers {

// static
ContainersManager* ContainersManagerFactory::GetForProfile(Profile* profile) {
  return static_cast<ContainersManager*>(
      GetInstance()->GetServiceForBrowserContext(profile, true));
}

// static
ContainersManagerFactory* ContainersManagerFactory::GetInstance() {
  static base::NoDestructor<ContainersManagerFactory> instance;
  return instance.get();
}

ContainersManagerFactory::ContainersManagerFactory()
    : ProfileKeyedServiceFactory("ContainersManager",
                                 ProfileSelections::BuildForRegularProfile()) {
  DependsOn(TabRestoreServiceFactory::GetInstance());
}

ContainersManagerFactory::~ContainersManagerFactory() = default;

std::unique_ptr<KeyedService>
ContainersManagerFactory::BuildServiceInstanceForBrowserContext(
    content::BrowserContext* context) const {
  return std::make_unique<ContainersManager>(
      Profile::FromBrowserContext(context));
}

bool ContainersManagerFactory::ServiceIsCreatedWithBrowserContext() const {
  return true;
}

void ContainersManagerFactory::RegisterProfilePrefs(
    user_prefs::PrefRegistrySyncable* registry) {
  ContainersManager::RegisterProfilePrefs(registry);
}

}  // namespace containers
