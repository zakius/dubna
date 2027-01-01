// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_SETTINGS_OVERRIDES_FIREFOX_DEFAULT_SEARCH_H_
#define CHROME_BROWSER_EXTENSIONS_API_SETTINGS_OVERRIDES_FIREFOX_DEFAULT_SEARCH_H_

#include <string>

#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "extensions/common/extension_id.h"

class Profile;
class TemplateURL;
class TemplateURLService;

namespace extensions {

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): the default search engine
// that a Firefox add-on asks for with is_default in its
// chrome_settings_overrides.search_provider.
//
// As in Firefox, an add-on makes one of the browser's own engines the default
// by itself, and the user is asked about any other. Only an install, or the
// user turning the add-on on, does that; an update never does. When the add-on
// goes, the default is again that of the add-on before it, or what the user had
// before them all, unless the user has picked another engine since.
//
// Each add-on's part is in its extension prefs: the engine it made the default,
// and the user's pick before that.
class FirefoxDefaultSearch {
 public:
  enum class Start {
    kInstall,
    // The user turned the add-on on again.
    kEnable,
    // The browser's start, an update or a reload.
    kOther,
  };

  FirefoxDefaultSearch(Profile* profile, TemplateURLService* service);
  FirefoxDefaultSearch(const FirefoxDefaultSearch&) = delete;
  FirefoxDefaultSearch& operator=(const FirefoxDefaultSearch&) = delete;
  ~FirefoxDefaultSearch();

  // `engine` is the one that the add-on asks for, now in the service's list,
  // and null for an add-on that asks for none.
  void OnStarted(const Extension& extension, TemplateURL* engine, Start start);
  // The user turned the add-on off or removed it. Its own engine is still in
  // the service's list.
  void OnStopped(const ExtensionId& extension_id);

  // Whether the user picked the engine as the default, or agreed to an
  // add-on's. It isn't the default while a policy or an extension sets one.
  bool IsPicked(const TemplateURL& engine) const;
  // Makes `engine` the user's pick, or the browser's own default if it's null.
  void Pick(TemplateURL* engine);

 private:
  // The GUID of the user's pick, empty if there is none.
  std::string PickedGuid() const;
  // The enabled add-on that was installed last of those that made an engine the
  // default, without `except`. Null if there is none.
  const Extension* LastInControl(const ExtensionId& except) const;
  // Takes the default back from the add-on, if it still has it.
  void GiveBack(const ExtensionId& extension_id);
  void MakeDefault(const Extension& extension, TemplateURL* engine);
  void Ask(const ExtensionId& extension_id, const std::string& engine_guid);
  void OnAgreed(const ExtensionId& extension_id,
                const std::string& engine_guid);

  const raw_ptr<Profile> profile_;
  const raw_ptr<TemplateURLService> service_;
  base::WeakPtrFactory<FirefoxDefaultSearch> weak_factory_{this};
};

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_SETTINGS_OVERRIDES_FIREFOX_DEFAULT_SEARCH_H_
