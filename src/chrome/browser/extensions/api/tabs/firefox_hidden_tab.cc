// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/tabs/firefox_hidden_tab.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/no_destructor.h"
#include "base/scoped_observation.h"
#include "base/task/sequenced_task_runner.h"
#include "build/build_config.h"
#include "chrome/browser/media/webrtc/media_capture_devices_dispatcher.h"
#include "chrome/browser/media/webrtc/media_stream_capture_indicator.h"
#include "components/tabs/public/tab_collection.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/web_contents.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/browser/extension_registry_observer.h"
#include "extensions/browser/unloaded_extension_reason.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/mojom/api_permission_id.mojom-shared.h"
#include "extensions/common/permissions/permissions_data.h"

#if !BUILDFLAG(IS_ANDROID)
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/sessions/session_service.h"
#include "chrome/browser/sessions/session_service_factory.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "components/sessions/content/session_tab_helper.h"
#include "components/sessions/core/session_id.h"
#endif

namespace extensions {

namespace {

// The key of the session's data for the tab.
constexpr char kHiddenByKey[] = "dubna.firefox_hidden_by";

// Whether `extension_id` is an enabled Firefox add-on with tabHide.
bool MayHideTabs(content::BrowserContext* context,
                 const ExtensionId& extension_id) {
  const Extension* extension =
      ExtensionRegistry::Get(context)->enabled_extensions().GetByID(
          extension_id);
  return extension && IsFirefoxAddOn(*extension) &&
         extension->permissions_data()->HasAPIPermission(
             mojom::APIPermissionID::kTabHide);
}

// A tab that is hidden, for as long as it is.
class HiddenTab : public ExtensionRegistryObserver {
 public:
  HiddenTab(tabs::TabInterface& tab, const ExtensionId& hidden_by);
  HiddenTab(const HiddenTab&) = delete;
  HiddenTab& operator=(const HiddenTab&) = delete;
  ~HiddenTab() override = default;

  const ExtensionId& hidden_by() const { return hidden_by_; }

 private:
  // ExtensionRegistryObserver:
  void OnExtensionUnloaded(content::BrowserContext* browser_context,
                           const Extension* extension,
                           UnloadedExtensionReason reason) override;
  void OnShutdown(ExtensionRegistry* registry) override;

  const tabs::TabHandle tab_;
  const ExtensionId hidden_by_;
  base::CallbackListSubscription activated_subscription_;
  base::CallbackListSubscription pinned_subscription_;
  base::ScopedObservation<ExtensionRegistry, ExtensionRegistryObserver>
      registry_observation_{this};
};

// By handle rather than on the tab, so that the many calls of
// IsFirefoxHiddenTab() cost nothing while no tab is hidden. A handle is never
// used for a second tab. HideFirefoxTab() drops the tabs that closed.
std::map<tabs::TabHandle, std::unique_ptr<HiddenTab>>& HiddenTabs() {
  static base::NoDestructor<
      std::map<tabs::TabHandle, std::unique_ptr<HiddenTab>>>
      hidden_tabs;
  return *hidden_tabs;
}

base::RepeatingCallbackList<void(tabs::TabInterface*)>& ChangedCallbacks() {
  static base::NoDestructor<
      base::RepeatingCallbackList<void(tabs::TabInterface*)>>
      callbacks;
  return *callbacks;
}

void OnTabActivated(tabs::TabInterface* tab) {
  ShowFirefoxTab(*tab);
}

void OnTabPinnedStateChanged(tabs::TabInterface* tab, bool pinned) {
  if (pinned) {
    ShowFirefoxTab(*tab);
  }
}

// Shows `handle`'s tab unless the add-on that hid it may still hide tabs.
void ShowUnlessStillAllowed(tabs::TabHandle handle) {
  tabs::TabInterface* tab = handle.Get();
  auto hidden = HiddenTabs().find(handle);
  if (tab && hidden != HiddenTabs().end() &&
      !MayHideTabs(tab->GetContents()->GetBrowserContext(),
                   hidden->second->hidden_by())) {
    ShowFirefoxTab(*tab);
  }
}

HiddenTab::HiddenTab(tabs::TabInterface& tab, const ExtensionId& hidden_by)
    : tab_(tab.GetHandle()), hidden_by_(hidden_by) {
  activated_subscription_ =
      tab.RegisterDidActivate(base::BindRepeating(&OnTabActivated));
  pinned_subscription_ = tab.RegisterPinnedStateChanged(
      base::BindRepeating(&OnTabPinnedStateChanged));
  registry_observation_.Observe(
      ExtensionRegistry::Get(tab.GetContents()->GetBrowserContext()));
}

void HiddenTab::OnExtensionUnloaded(content::BrowserContext* browser_context,
                                    const Extension* extension,
                                    UnloadedExtensionReason reason) {
  // The session keeps the tab hidden when the browser quits.
  if (extension->id() != hidden_by_ ||
      reason == UnloadedExtensionReason::PROFILE_SHUTDOWN) {
    return;
  }
  if (reason == UnloadedExtensionReason::UPDATE) {
    // The new version is added in this task, if it is enabled at all.
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&ShowUnlessStillAllowed, tab_));
    return;
  }
  if (tabs::TabInterface* tab = tab_.Get()) {
    ShowFirefoxTab(*tab);  // Deletes `this`.
  }
}

void HiddenTab::OnShutdown(ExtensionRegistry* registry) {
  registry_observation_.Reset();
}

// Writes `tab`'s state to the session of its window. A session that the
// browser saves anew asks FirefoxHiddenTabSessionData().
void SaveToSession(tabs::TabInterface& tab, const std::string& hidden_by) {
#if !BUILDFLAG(IS_ANDROID)
  content::WebContents* contents = tab.GetContents();
  SessionService* service = SessionServiceFactory::GetForProfile(
      Profile::FromBrowserContext(contents->GetBrowserContext()));
  SessionID window_id =
      sessions::SessionTabHelper::IdForWindowContainingTab(contents);
  SessionID tab_id = sessions::SessionTabHelper::IdForTab(contents);
  if (service && window_id.is_valid() && tab_id.is_valid()) {
    service->AddTabExtraData(window_id, tab_id, kHiddenByKey, hidden_by);
  }
#endif
}

// `tab`, with the tab it shares a split view with.
std::vector<tabs::TabInterface*> WithSplitView(tabs::TabInterface& tab) {
  if (!tab.IsSplit()) {
    return {&tab};
  }
  return tab.GetParentCollection()->GetTabsRecursive();
}

// Whether the page uses the camera or the microphone, or shares a tab, a
// window or the screen.
bool IsSharing(content::WebContents* contents) {
  scoped_refptr<MediaStreamCaptureIndicator> indicator =
      MediaCaptureDevicesDispatcher::GetInstance()
          ->GetMediaStreamCaptureIndicator();
  return indicator->IsCapturingUserMedia(contents) ||
         indicator->IsCapturingTab(contents) ||
         indicator->IsCapturingWindow(contents) ||
         indicator->IsCapturingDisplay(contents);
}

bool CanHide(const tabs::TabInterface* tab) {
  return !tab->IsActivated() && !tab->IsPinned() &&
         !IsSharing(tab->GetContents());
}

}  // namespace

bool IsFirefoxHiddenTab(const tabs::TabInterface& tab) {
  return !HiddenTabs().empty() && HiddenTabs().contains(tab.GetHandle());
}

bool HideFirefoxTab(tabs::TabInterface& tab, const ExtensionId& extension_id) {
  std::erase_if(HiddenTabs(),
                [](const auto& entry) { return !entry.first.Get(); });

  if (IsFirefoxHiddenTab(tab) || !CanHide(&tab)) {
    return false;
  }
#if !BUILDFLAG(IS_ANDROID)
  if (!std::ranges::all_of(WithSplitView(tab), &CanHide)) {
    tab.GetBrowserWindowInterface()->GetTabStripModel()->RemoveSplit(
        *tab.GetSplit());
  }
#endif
  std::vector<tabs::TabInterface*> tabs = WithSplitView(tab);
  for (tabs::TabInterface* hiding : tabs) {
    if (!HiddenTabs()
             .try_emplace(hiding->GetHandle(),
                          std::make_unique<HiddenTab>(*hiding, extension_id))
             .second) {
      continue;
    }
    SaveToSession(*hiding, extension_id);
    ChangedCallbacks().Notify(hiding);
  }
  return true;
}

void ShowFirefoxTab(tabs::TabInterface& tab) {
  for (tabs::TabInterface* showing : WithSplitView(tab)) {
    if (HiddenTabs().erase(showing->GetHandle())) {
      SaveToSession(*showing, std::string());
      ChangedCallbacks().Notify(showing);
    }
  }
}

base::CallbackListSubscription AddFirefoxHiddenTabCallback(
    base::RepeatingCallback<void(tabs::TabInterface*)> callback) {
  return ChangedCallbacks().Add(std::move(callback));
}

std::map<std::string, std::string> FirefoxHiddenTabSessionData(
    const tabs::TabInterface& tab) {
  auto hidden = HiddenTabs().find(tab.GetHandle());
  if (hidden == HiddenTabs().end()) {
    return {};
  }
  return {{kHiddenByKey, hidden->second->hidden_by()}};
}

void RestoreFirefoxHiddenTab(
    content::WebContents& contents,
    const std::map<std::string, std::string>& session_data) {
  auto hidden_by = session_data.find(kHiddenByKey);
  if (hidden_by != session_data.end() &&
      MayHideTabs(contents.GetBrowserContext(), hidden_by->second)) {
    HideFirefoxTab(*tabs::TabInterface::GetFromContents(&contents),
                   hidden_by->second);
  }
}

}  // namespace extensions
