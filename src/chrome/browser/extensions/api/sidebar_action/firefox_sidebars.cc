// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/sidebar_action/firefox_sidebars.h"

#include <utility>

#include "base/no_destructor.h"
#include "base/values.h"
#include "extensions/common/extension.h"
#include "extensions/common/manifest.h"

namespace extensions {

FirefoxSidebars::Values::Values() = default;
FirefoxSidebars::Values::Values(const Values&) = default;
FirefoxSidebars::Values& FirefoxSidebars::Values::operator=(const Values&) =
    default;
FirefoxSidebars::Values::~Values() = default;

FirefoxSidebars::FirefoxSidebars(content::BrowserContext* context) {
  registry_observation_.Observe(ExtensionRegistry::Get(context));
}

FirefoxSidebars::~FirefoxSidebars() = default;

// static
FirefoxSidebars* FirefoxSidebars::Get(content::BrowserContext* context) {
  return BrowserContextKeyedAPIFactory<FirefoxSidebars>::Get(context);
}

// static
BrowserContextKeyedAPIFactory<FirefoxSidebars>*
FirefoxSidebars::GetFactoryInstance() {
  static base::NoDestructor<BrowserContextKeyedAPIFactory<FirefoxSidebars>>
      instance;
  return instance.get();
}

FirefoxSidebars::Values FirefoxSidebars::GetValues(const Extension& extension,
                                                   int window_id,
                                                   int tab_id) const {
  Values result;
  if (const auto of_extension = values_.find(extension.id());
      of_extension != values_.end()) {
    // Without a tab, the window's values come first, not the global ones.
    const int first = tab_id == kGlobal ? window_id : tab_id;
    for (int key : {first, window_id, kGlobal}) {
      const auto found = of_extension->second.find(key);
      if (found == of_extension->second.end()) {
        continue;
      }
      const Values& values = found->second;
      if (!result.title) {
        result.title = values.title;
      }
      if (!result.panel) {
        result.panel = values.panel;
      }
      if (!result.icon) {
        result.icon = values.icon;
      }
    }
  }

  const base::DictValue* sidebar =
      extension.manifest()->available_values().FindDict("sidebar_action");
  if (!result.title) {
    const std::string* title =
        sidebar ? sidebar->FindString("default_title") : nullptr;
    result.title = title && !title->empty() ? *title : extension.name();
  }
  if (!result.panel) {
    const std::string* panel =
        sidebar ? sidebar->FindString("default_panel") : nullptr;
    result.panel = panel ? extension.ResolveExtensionURL(*panel) : GURL();
  }
  return result;
}

void FirefoxSidebars::SetTitle(const ExtensionId& extension_id,
                               int key,
                               std::optional<std::string> title) {
  values_[extension_id][key].title = std::move(title);
  changed_callbacks_.Notify(extension_id);
}

void FirefoxSidebars::SetPanel(const ExtensionId& extension_id,
                               int key,
                               std::optional<GURL> panel) {
  values_[extension_id][key].panel = std::move(panel);
  changed_callbacks_.Notify(extension_id);
}

void FirefoxSidebars::SetIcon(const ExtensionId& extension_id,
                              int key,
                              std::optional<gfx::Image> icon) {
  values_[extension_id][key].icon = std::move(icon);
  changed_callbacks_.Notify(extension_id);
}

base::CallbackListSubscription FirefoxSidebars::AddChangedCallback(
    base::RepeatingCallback<void(const ExtensionId&)> callback) {
  return changed_callbacks_.Add(std::move(callback));
}

void FirefoxSidebars::OpenInOtherProfile(const ExtensionId& extension_id,
                                         int window_id,
                                         const GURL& url) {
  other_profile_callbacks_.Notify(extension_id, window_id, url);
}

base::CallbackListSubscription FirefoxSidebars::AddOtherProfileCallback(
    base::RepeatingCallback<void(const ExtensionId&, int, const GURL&)>
        callback) {
  return other_profile_callbacks_.Add(std::move(callback));
}

void FirefoxSidebars::OnExtensionUnloaded(
    content::BrowserContext* browser_context,
    const Extension* extension,
    UnloadedExtensionReason reason) {
  values_.erase(extension->id());
}

void FirefoxSidebars::Shutdown() {
  registry_observation_.Reset();
}

}  // namespace extensions
