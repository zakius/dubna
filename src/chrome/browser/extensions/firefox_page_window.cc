// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/firefox_page_window.h"

#include "chrome/browser/extensions/chrome_extension_web_contents_observer.h"
#include "chrome/browser/extensions/window_controller.h"
#include "chrome/browser/profiles/profile.h"
#include "components/guest_view/buildflags/buildflags.h"
#include "components/sessions/content/session_tab_helper.h"
#include "content/public/browser/web_contents.h"
#include "extensions/browser/extension_function_dispatcher.h"
#include "extensions/browser/extension_util.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/mojom/frame.mojom.h"

#if BUILDFLAG(ENABLE_GUEST_VIEW)
#include "components/guest_view/browser/guest_view_base.h"
#endif

namespace extensions {

FirefoxPageWindow ChromeExtensionWebContentsObserver::GetFirefoxPageWindow(
    const Extension& extension) {
  const WindowController* window = dispatcher()->GetExtensionWindowController();
  if (!window) {
    return FirefoxPageWindow();
  }
  // A page of the private profile reaches only add-ons that may see it. The
  // popup of a "spanning" add-on in a private window is a page of the normal
  // profile, and its messages reach every add-on.
  content::BrowserContext* page_context = web_contents()->GetBrowserContext();
  if (window->profile() != page_context &&
      !util::CanCrossIncognito(&extension, page_context)) {
    return FirefoxPageWindow();
  }
  return {.window_id = window->GetWindowId(),
          .incognito = window->profile()->IsOffTheRecord()};
}

void ChromeExtensionWebContentsObserver::SetFirefoxOptionsTab(
    content::RenderFrameHost& render_frame_host) {
#if BUILDFLAG(ENABLE_GUEST_VIEW)
  const Extension* const extension =
      GetExtensionFromFrame(&render_frame_host, /*verify_url=*/false);
  if (!extension || !IsFirefoxAddOn(*extension)) {
    return;
  }
  const guest_view::GuestViewBase* const guest =
      guest_view::GuestViewBase::FromRenderFrameHost(&render_frame_host);
  // The guest is not attached to its page yet.
  content::WebContents* const owner =
      guest ? guest->owner_web_contents() : nullptr;
  sessions::SessionTabHelper* const tab =
      owner ? sessions::SessionTabHelper::FromWebContents(owner) : nullptr;
  mojom::LocalFrame* const frame = GetLocalFrame(&render_frame_host);
  // A guest in its owner's own frame tree already has the tab's IDs.
  if (!tab || !frame ||
      owner == content::WebContents::FromRenderFrameHost(&render_frame_host)) {
    return;
  }
  frame->SetTabId(tab->session_id().id());
  frame->UpdateBrowserWindowId(tab->window_id().id());
  ListenToWindowIdChangesFrom(tab);
#endif
}

}  // namespace extensions
