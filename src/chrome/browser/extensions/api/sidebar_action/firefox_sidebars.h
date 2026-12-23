// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_SIDEBAR_ACTION_FIREFOX_SIDEBARS_H_
#define CHROME_BROWSER_EXTENSIONS_API_SIDEBAR_ACTION_FIREFOX_SIDEBARS_H_

#include <map>
#include <optional>
#include <string>

#include "base/callback_list.h"
#include "base/functional/callback.h"
#include "base/scoped_observation.h"
#include "extensions/browser/browser_context_keyed_api_factory.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/browser/extension_registry_observer.h"
#include "extensions/common/extension_id.h"
#include "ui/gfx/image/image.h"
#include "url/gurl.h"

namespace extensions {

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): the title, page and icon
// that add-ons give their sidebar with sidebarAction, for a tab, a window or
// everywhere. A tab's value wins over its window's, and that over the global
// one, under which are the manifest's. As in Firefox, they last until the
// add-on unloads. One window has one sidebar, which follows the active tab;
// Chromium's sidePanel gives a tab a panel of its own instead, so
// SidePanelService can't hold these. Private windows share the values.
class FirefoxSidebars : public BrowserContextKeyedAPI,
                        public ExtensionRegistryObserver {
 public:
  struct Values {
    Values();
    Values(const Values&);
    Values& operator=(const Values&);
    ~Values();

    std::optional<std::string> title;
    std::optional<GURL> panel;
    std::optional<gfx::Image> icon;
  };

  // The key of the global values. A tab's or a window's is its ID, which come
  // from one counter (SessionID), so the two never clash.
  static constexpr int kGlobal = -1;

  explicit FirefoxSidebars(content::BrowserContext* context);
  FirefoxSidebars(const FirefoxSidebars&) = delete;
  FirefoxSidebars& operator=(const FirefoxSidebars&) = delete;
  ~FirefoxSidebars() override;

  static FirefoxSidebars* Get(content::BrowserContext* context);
  static BrowserContextKeyedAPIFactory<FirefoxSidebars>* GetFactoryInstance();

  // The values that hold for the tab `tab_id` of the window `window_id`, each
  // kGlobal for none. The title and the page are always there; no icon means
  // the manifest's.
  Values GetValues(const Extension& extension, int window_id, int tab_id) const;

  // Sets the value of a tab, a window or kGlobal, or clears it for nullopt.
  void SetTitle(const ExtensionId& extension_id,
                int key,
                std::optional<std::string> title);
  void SetPanel(const ExtensionId& extension_id,
                int key,
                std::optional<GURL> panel);
  void SetIcon(const ExtensionId& extension_id,
               int key,
               std::optional<gfx::Image> icon);

  // `callback` gets the ID of each add-on that sets or clears a value.
  base::CallbackListSubscription AddChangedCallback(
      base::RepeatingCallback<void(const ExtensionId&)> callback);

  // The sidebar of `extension_id` in the private window `window_id` goes to
  // `url`, which belongs in the window's other profile: a website in the
  // private one, a page of an add-on that isn't split in the normal one. A
  // page can't change its profile, so the sidebar must open anew
  // (firefox_sidebar_navigation_throttle.h).
  void OpenInOtherProfile(const ExtensionId& extension_id,
                          int window_id,
                          const GURL& url);

  // `callback` gets the arguments of each OpenInOtherProfile().
  base::CallbackListSubscription AddOtherProfileCallback(
      base::RepeatingCallback<void(const ExtensionId&, int, const GURL&)>
          callback);

 private:
  friend class BrowserContextKeyedAPIFactory<FirefoxSidebars>;

  static const char* service_name() { return "FirefoxSidebars"; }
  static const bool kServiceRedirectedInIncognito = true;

  // ExtensionRegistryObserver:
  void OnExtensionUnloaded(content::BrowserContext* browser_context,
                           const Extension* extension,
                           UnloadedExtensionReason reason) override;

  // KeyedService:
  void Shutdown() override;

  std::map<ExtensionId, std::map<int, Values>> values_;
  base::RepeatingCallbackList<void(const ExtensionId&)> changed_callbacks_;
  base::RepeatingCallbackList<void(const ExtensionId&, int, const GURL&)>
      other_profile_callbacks_;
  base::ScopedObservation<ExtensionRegistry, ExtensionRegistryObserver>
      registry_observation_{this};
};

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_SIDEBAR_ACTION_FIREFOX_SIDEBARS_H_
