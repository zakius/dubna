// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_SETTINGS_OVERRIDES_FIREFOX_SEARCH_ENGINES_H_
#define CHROME_BROWSER_EXTENSIONS_API_SETTINGS_OVERRIDES_FIREFOX_SEARCH_ENGINES_H_

#include <string>

#include "base/callback_list.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "base/task/cancelable_task_tracker.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/browser/extension_registry_observer.h"
#include "extensions/common/extension_id.h"
#include "url/gurl.h"

class Profile;
class SkBitmap;
class TemplateURL;
class TemplateURLService;

namespace favicon_base {
struct FaviconRawBitmapResult;
}

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): the search engine of a
// Firefox add-on's chrome_settings_overrides.search_provider is in the user's
// list of engines while the add-on is enabled.
//
// The engine never becomes the default by itself, whatever is_default says:
// only the user picks it. It is an ordinary engine (TemplateURL::NORMAL), since
// the user can't make an extension-controlled one the default. When the add-on
// goes, a default that the user picked goes back to the browser's own.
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
  void OnExtensionLoaded(content::BrowserContext* browser_context,
                         const Extension* extension) override;
  void OnExtensionUnloaded(content::BrowserContext* browser_context,
                           const Extension* extension,
                           UnloadedExtensionReason reason) override;

  void OnServiceLoaded();
  // Brings the list up to date, once it and the enabled add-ons have loaded.
  void RegisterAll();

  // Adds the add-on's engine, or brings it up to date.
  void Register(const Extension& extension);
  void Remove(TemplateURL* engine);
  // Whether the user picked the engine as the default. It isn't the default
  // while a policy or an extension sets one.
  bool IsPicked(const TemplateURL& engine) const;

  // Has the browser's icon database hold the icon at `icon_url`, a file of the
  // add-on, where Settings and search.get() look for an engine's icon.
  void LoadIcon(const ExtensionId& extension_id, const GURL& icon_url);
  void OnStoredIcon(const ExtensionId& extension_id,
                    const GURL& icon_url,
                    const favicon_base::FaviconRawBitmapResult& stored);
  void OnIconFileRead(const ExtensionId& extension_id,
                      const GURL& icon_url,
                      std::string bytes);
  void OnIcon(const ExtensionId& extension_id,
              const GURL& icon_url,
              const SkBitmap& icon);

  const raw_ptr<Profile> profile_;
  // Null in some unit tests.
  const raw_ptr<TemplateURLService> service_;

  base::CallbackListSubscription service_loaded_;
  base::CancelableTaskTracker icon_tracker_;
  base::ScopedObservation<ExtensionRegistry, ExtensionRegistryObserver>
      registry_observation_{this};
  base::WeakPtrFactory<FirefoxSearchEngines> weak_factory_{this};
};

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_SETTINGS_OVERRIDES_FIREFOX_SEARCH_ENGINES_H_
