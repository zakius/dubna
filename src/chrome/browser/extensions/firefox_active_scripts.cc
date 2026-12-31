// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

// Firefox add-ons (dubna's webextensions/README.md): a click on the button of
// a Manifest V3 add-on that has no access to the page's site gives it activeTab
// and runs its content scripts that match the page, manifest's and registered
// ones, in the top frame and in the frames of the same origin (Firefox's
// TabManagerBase.activateScripts() and handleActivateScripts()). Then onClicked
// fires or the popup opens, as after any click.
//
// Chromium instead lets the manifest's scripts wait in the top frame alone. A
// click runs those and no onClicked, and one with document_start scripts wants
// a reload first. Firefox add-ons with Manifest V2 keep that: Firefox has no
// way to withhold a site from them.
//
// This gives no access that the click doesn't: the scripts run by the
// permissions that activeTab granted, which end with the page
// (ActiveTabPermissionGranter), and the renderer checks them for each frame. It
// also keeps count of the frames that a click reached
// (extensions/renderer/firefox_active_scripts.h).

#include "chrome/browser/extensions/extension_action_runner.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "extensions/browser/extension_action.h"
#include "extensions/browser/extension_web_contents_observer.h"
#include "extensions/browser/permissions/active_tab_permission_granter.h"
#include "extensions/browser/script_injection_tracker.h"
#include "extensions/common/api/extension_action/action_info.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/firefox_host_permissions.h"
#include "extensions/common/mojom/frame.mojom.h"
#include "extensions/common/permissions/permissions_data.h"

namespace extensions {

namespace {

// Whether `extension` has access to `url` without activeTab.
bool HasSiteAccess(const Extension& extension, const GURL& url) {
  constexpr int kNoTab = -1;
  const PermissionsData& permissions = *extension.permissions_data();
  return permissions.GetPageAccess(url, kNoTab, /*error=*/nullptr) ==
             PermissionsData::PageAccess::kAllowed ||
         permissions.GetContentScriptAccess(url, kNoTab, /*error=*/nullptr) ==
             PermissionsData::PageAccess::kAllowed;
}

}  // namespace

// static
bool ExtensionActionRunner::ClickRunsFirefoxScripts(
    const Extension& extension) {
  return IsFirefoxAddOn(extension) && extension.manifest_version() >= 3;
}

// static
bool ExtensionActionRunner::IsFirefoxActionDisabled(
    const Extension& extension,
    const ExtensionAction& action,
    int tab_id) {
  // One without a button has a synthesized action, which is never visible.
  return ClickRunsFirefoxScripts(extension) &&
         !ActionInfo::GetExtensionActionInfo(&extension)->synthesized &&
         !action.GetIsVisible(tab_id);
}

bool ExtensionActionRunner::FirefoxClickGivesAccess(
    const Extension& extension) {
  const GURL& url = web_contents()->GetLastCommittedURL();
  return ClickRunsFirefoxScripts(extension) && !HasSiteAccess(extension, url) &&
         (ActiveTabPermissionGranter::FromWebContents(web_contents())
              ->IsGranted(&extension) ||
          IsFirefoxOptionalSite(extension, url));
}

void ExtensionActionRunner::RunFirefoxScripts(const Extension& extension) {
  if (!FirefoxClickGivesAccess(extension) ||
      !ActiveTabPermissionGranter::FromWebContents(web_contents())
           ->IsGranted(&extension)) {
    return;
  }

  // The click did all that waited for the user.
  if (WantsToRun(&extension)) {
    auto pending = pending_scripts_.extract(extension.id());
    if (pending) {
      RunCallbackOnPendingScript(pending.mapped(), /*granted=*/false);
    }
    web_request_blocked_.erase(extension.id());
    NotifyChange(&extension);
  }

  content::RenderFrameHost* page = web_contents()->GetPrimaryMainFrame();
  page->ForEachRenderFrameHost([&](content::RenderFrameHost* frame) {
    mojom::LocalFrame* renderer =
        ExtensionWebContentsObserver::GetForWebContents(web_contents())
            ->GetLocalFrame(frame);
    if (!renderer || !frame->GetLastCommittedOrigin().IsSameOriginWith(
                         page->GetLastCommittedOrigin())) {
      return;
    }
    ScriptInjectionTracker::WillRunFirefoxScripts(
        base::PassKey<ExtensionActionRunner>(), *frame, extension);
    renderer->RunFirefoxScripts(extension.id());
  });
}

}  // namespace extensions
