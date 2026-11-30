// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_CONTEXTUAL_IDENTITIES_CONTEXTUAL_IDENTITIES_API_H_
#define CHROME_BROWSER_EXTENSIONS_API_CONTEXTUAL_IDENTITIES_CONTEXTUAL_IDENTITIES_API_H_

#include <map>
#include <string>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "base/scoped_observation.h"
#include "base/values.h"
#include "chrome/browser/containers/container.h"
#include "chrome/browser/containers/containers_service.h"
#include "components/prefs/pref_change_registrar.h"
#include "extensions/browser/browser_context_keyed_api_factory.h"
#include "extensions/browser/extension_function.h"

class Profile;

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): Firefox's
// contextualIdentities API over the user's containers, and its site
// associations over Traffic Control's rules for one site. Fires onCreated,
// onUpdated, onRemoved and onSiteAssociationChanged when the user's list or
// rules change, from Settings, sync or an add-on.
class ContextualIdentitiesAPI : public BrowserContextKeyedAPI,
                                public containers::ContainersService::Observer {
 public:
  explicit ContextualIdentitiesAPI(content::BrowserContext* context);
  ContextualIdentitiesAPI(const ContextualIdentitiesAPI&) = delete;
  ContextualIdentitiesAPI& operator=(const ContextualIdentitiesAPI&) = delete;
  ~ContextualIdentitiesAPI() override;

  static BrowserContextKeyedAPIFactory<ContextualIdentitiesAPI>*
  GetFactoryInstance();

 private:
  friend class BrowserContextKeyedAPIFactory<ContextualIdentitiesAPI>;

  static const char* service_name() { return "ContextualIdentitiesAPI"; }
  static const bool kServiceIsNULLWhileTesting = true;
  static const bool kServiceRedirectedInIncognito = true;

  // containers::ContainersService::Observer:
  void OnContainersChanged() override;

  // Fires onSiteAssociationChanged for each site whose association changed.
  void OnSiteAssociationsChanged();

  void Dispatch(const char* event_name, base::DictValue change_info);

  raw_ptr<Profile> profile_;
  base::ScopedObservation<containers::ContainersService,
                          containers::ContainersService::Observer>
      observation_{this};
  // The user's list at the last change, to tell what changed.
  std::vector<containers::Container> last_containers_;
  PrefChangeRegistrar rules_;
  // The site associations at the last change, by site: the container's id.
  std::map<std::string, std::string> last_associations_;
};

template <>
void BrowserContextKeyedAPIFactory<
    ContextualIdentitiesAPI>::DeclareFactoryDependencies();

// Their histogram values are UNKNOWN, so that the upstreams' additions to that
// enum can't conflict with them.
class ContextualIdentitiesQueryFunction : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("contextualIdentities.query", UNKNOWN)

 protected:
  ~ContextualIdentitiesQueryFunction() override = default;
  ResponseAction Run() override;
};

class ContextualIdentitiesGetFunction : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("contextualIdentities.get", UNKNOWN)

 protected:
  ~ContextualIdentitiesGetFunction() override = default;
  ResponseAction Run() override;
};

// Changes the user's list as Settings does (ContainersService::SetContainers),
// so that a deleted container's tabs close.
class ContextualIdentitiesCreateFunction : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("contextualIdentities.create", UNKNOWN)

 protected:
  ~ContextualIdentitiesCreateFunction() override = default;
  ResponseAction Run() override;
};

class ContextualIdentitiesUpdateFunction : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("contextualIdentities.update", UNKNOWN)

 protected:
  ~ContextualIdentitiesUpdateFunction() override = default;
  ResponseAction Run() override;
};

class ContextualIdentitiesMoveFunction : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("contextualIdentities.move", UNKNOWN)

 protected:
  ~ContextualIdentitiesMoveFunction() override = default;
  ResponseAction Run() override;
};

class ContextualIdentitiesRemoveFunction : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("contextualIdentities.remove", UNKNOWN)

 protected:
  ~ContextualIdentitiesRemoveFunction() override = default;
  ResponseAction Run() override;
};

class ContextualIdentitiesGetSupportedColorsFunction : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("contextualIdentities.getSupportedColors",
                             UNKNOWN)

 protected:
  ~ContextualIdentitiesGetSupportedColorsFunction() override = default;
  ResponseAction Run() override;
};

class ContextualIdentitiesGetSupportedIconsFunction : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("contextualIdentities.getSupportedIcons", UNKNOWN)

 protected:
  ~ContextualIdentitiesGetSupportedIconsFunction() override = default;
  ResponseAction Run() override;
};

// Firefox's site association of a site with a container is the site's
// Traffic Control rule (containers::SiteOf()), which the user sees and edits
// in Settings.
class ContextualIdentitiesSetSiteAssociationFunction
    : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("contextualIdentities.setSiteAssociation",
                             UNKNOWN)

 protected:
  ~ContextualIdentitiesSetSiteAssociationFunction() override = default;
  ResponseAction Run() override;
};

class ContextualIdentitiesRemoveSiteAssociationFunction
    : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("contextualIdentities.removeSiteAssociation",
                             UNKNOWN)

 protected:
  ~ContextualIdentitiesRemoveSiteAssociationFunction() override = default;
  ResponseAction Run() override;
};

class ContextualIdentitiesGetSiteAssociationFunction
    : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("contextualIdentities.getSiteAssociation",
                             UNKNOWN)

 protected:
  ~ContextualIdentitiesGetSiteAssociationFunction() override = default;
  ResponseAction Run() override;
};

class ContextualIdentitiesQuerySiteAssociationsFunction
    : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("contextualIdentities.querySiteAssociations",
                             UNKNOWN)

 protected:
  ~ContextualIdentitiesQuerySiteAssociationsFunction() override = default;
  ResponseAction Run() override;
};

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_CONTEXTUAL_IDENTITIES_CONTEXTUAL_IDENTITIES_API_H_
