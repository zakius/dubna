// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_SETTINGS_OVERRIDES_FIREFOX_SEARCH_ENGINES_H_
#define CHROME_BROWSER_EXTENSIONS_API_SETTINGS_OVERRIDES_FIREFOX_SEARCH_ENGINES_H_

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>

#include "base/callback_list.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "base/task/cancelable_task_tracker.h"
#include "chrome/browser/extensions/api/settings_overrides/firefox_default_search.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/browser/extension_registry_observer.h"
#include "extensions/common/extension_id.h"
#include "url/gurl.h"

class Profile;
class SkBitmap;
class TemplateURL;
class TemplateURLService;
struct TemplateURLData;

namespace favicon_base {
struct FaviconRawBitmapResult;
}

namespace network {
class SimpleURLLoader;
}

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): the search engine of a
// Firefox add-on's chrome_settings_overrides.search_provider is in the user's
// list of engines while the add-on is enabled.
//
// It is an ordinary engine (TemplateURL::NORMAL), since the user can't make an
// extension-controlled one the default. Whether it becomes the default is up to
// FirefoxDefaultSearch. An add-on that names one of the browser's own engines
// brings none: it means that one.
//
// TemplateURLService keeps ordinary engines in the profile and syncs them. An
// add-on's isn't synced (template_url_service.cc), and one whose add-on went
// while TemplateURLService wasn't loaded goes once it is.
class FirefoxSearchEngines : public ExtensionRegistryObserver {
 public:
  FirefoxSearchEngines(Profile* profile, TemplateURLService* service);
  FirefoxSearchEngines(const FirefoxSearchEngines&) = delete;
  FirefoxSearchEngines& operator=(const FirefoxSearchEngines&) = delete;
  ~FirefoxSearchEngines() override;

 private:
  // ExtensionRegistryObserver:
  void OnExtensionWillBeInstalled(content::BrowserContext* browser_context,
                                  const Extension* extension,
                                  bool is_update,
                                  const std::string& old_name) override;
  void OnExtensionLoaded(content::BrowserContext* browser_context,
                         const Extension* extension) override;
  void OnExtensionUnloaded(content::BrowserContext* browser_context,
                           const Extension* extension,
                           UnloadedExtensionReason reason) override;

  void OnServiceLoaded();
  // Brings the list up to date, once it and the enabled add-ons have loaded.
  void RegisterAll();

  // Adds the add-on's engine, or brings it up to date, and sees to the default.
  void Register(const Extension& extension);
  // What brought the add-on here. Asking forgets it.
  FirefoxDefaultSearch::Start TakeStart(const ExtensionId& extension_id);
  // The engine that the add-on's `data` became in the list.
  TemplateURL* AddOrUpdate(const Extension& extension, TemplateURLData data);
  void Remove(TemplateURL* engine);

  // Has the browser's icon database hold the icon at `icon_url`, a file of the
  // add-on or a web address, where Settings and search.get() look for an
  // engine's icon.
  void LoadIcon(const ExtensionId& extension_id, const GURL& icon_url);
  void OnStoredIcon(const ExtensionId& extension_id,
                    const GURL& icon_url,
                    const favicon_base::FaviconRawBitmapResult& stored);
  void OnIconDownloaded(const ExtensionId& extension_id,
                        const GURL& icon_url,
                        std::optional<std::string> bytes);
  void DecodeIcon(const ExtensionId& extension_id,
                  const GURL& icon_url,
                  std::string bytes);
  void OnIcon(const ExtensionId& extension_id,
              const GURL& icon_url,
              const SkBitmap& icon);

  const raw_ptr<Profile> profile_;
  // Null in some unit tests.
  const raw_ptr<TemplateURLService> service_;
  FirefoxDefaultSearch default_search_;
  // Installed, but not registered yet.
  std::set<ExtensionId> just_installed_;

  base::CallbackListSubscription service_loaded_;
  base::CancelableTaskTracker icon_tracker_;
  // The icons on their way from the web.
  std::map<ExtensionId, std::unique_ptr<network::SimpleURLLoader>>
      icon_loaders_;
  base::ScopedObservation<ExtensionRegistry, ExtensionRegistryObserver>
      registry_observation_{this};
  base::WeakPtrFactory<FirefoxSearchEngines> weak_factory_{this};
};

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_SETTINGS_OVERRIDES_FIREFOX_SEARCH_ENGINES_H_
