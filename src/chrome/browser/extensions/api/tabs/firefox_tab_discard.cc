// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/tabs/firefox_tab_discard.h"

#include <utility>

#include "base/barrier_closure.h"
#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/location.h"
#include "base/memory/weak_ptr.h"
#include "base/strings/string_number_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "build/build_config.h"
#include "chrome/browser/extensions/api/tabs/firefox_discarded_tab.h"
#include "chrome/browser/extensions/extension_tab_util.h"
#include "chrome/browser/resource_coordinator/lifecycle_unit_state.mojom.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_observer.h"

#if BUILDFLAG(IS_ANDROID)
#include "base/functional/callback_helpers.h"
#include "chrome/browser/resource_coordinator/utils.h"
#else
#include "chrome/browser/resource_coordinator/firefox_kept_tab.h"
#include "chrome/browser/resource_coordinator/tab_lifecycle_unit_external.h"
#endif

namespace extensions {

namespace {

void DiscardNow(content::WebContents& contents) {
  // A visible tab that isn't active is one in a split view.
  tabs::TabInterface* tab = tabs::TabInterface::MaybeGetFromContents(&contents);
  if (!tab || tab->IsActivated() ||
      contents.GetVisibility() == content::Visibility::VISIBLE ||
      IsFirefoxDiscardedTab(contents) ||
      contents.GetController().GetLastCommittedEntry()->IsInitialEntry()) {
    return;
  }
#if BUILDFLAG(IS_ANDROID)
  // As Chromium's own discards do on Android (page_discarder.cc), which always
  // keep the tab. Ending the process can close the tab.
  base::WeakPtr<content::WebContents> weak_contents = contents.GetWeakPtr();
  resource_coordinator::AttemptFastKillForDiscard(
      &contents, ::mojom::LifecycleUnitDiscardReason::EXTERNAL);
  if (weak_contents) {
    weak_contents->Discard(base::NullCallback());
  }
#else
  resource_coordinator::KeepTabWhenDiscarded(contents);
  resource_coordinator::TabLifecycleUnitExternal::FromWebContents(&contents)
      ->DiscardTab(::mojom::LifecycleUnitDiscardReason::EXTERNAL);
#endif
}

// Discards a tab once its top frame has no unfinished navigation, runs `done`
// and deletes itself.
class PendingDiscard : public content::WebContentsObserver {
 public:
  PendingDiscard(content::WebContents& contents, base::OnceClosure done)
      : content::WebContentsObserver(&contents), done_(std::move(done)) {}

  void DiscardWhenReady() {
    if (web_contents()->HasUncommittedNavigationInPrimaryMainFrame()) {
      return;
    }
    content::WebContents& contents = *web_contents();
    // On Android the discard may close the tab, which would end this twice.
    Observe(nullptr);
    DiscardNow(contents);
    Finish();
  }

  // content::WebContentsObserver:
  void DidFinishNavigation(
      content::NavigationHandle* navigation_handle) override {
    if (!navigation_handle->IsInPrimaryMainFrame()) {
      return;
    }
    // The page can't be unloaded while its commit is being announced.
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&PendingDiscard::DiscardWhenReady,
                                  weak_factory_.GetWeakPtr()));
  }
  void WebContentsDestroyed() override { Finish(); }

 private:
  ~PendingDiscard() override = default;

  void Finish() {
    std::move(done_).Run();
    delete this;
  }

  base::OnceClosure done_;
  base::WeakPtrFactory<PendingDiscard> weak_factory_{this};
};

}  // namespace

std::optional<std::string> DiscardFirefoxTabs(
    content::BrowserContext& browser_context,
    const std::vector<int>& tab_ids,
    bool include_incognito,
    base::OnceClosure done) {
  std::vector<base::WeakPtr<content::WebContents>> tabs;
  for (int tab_id : tab_ids) {
    content::WebContents* contents = nullptr;
    if (!ExtensionTabUtil::GetTabById(tab_id, &browser_context,
                                      include_incognito, &contents) ||
        !contents) {
      return "Invalid tab ID: " + base::NumberToString(tab_id);
    }
    tabs.push_back(contents->GetWeakPtr());
  }
  base::RepeatingClosure tab_done =
      base::BarrierClosure(tabs.size(), std::move(done));
  for (const base::WeakPtr<content::WebContents>& contents : tabs) {
    if (contents) {
      (new PendingDiscard(*contents, tab_done))->DiscardWhenReady();
    } else {
      tab_done.Run();
    }
  }
  return std::nullopt;
}

}  // namespace extensions
