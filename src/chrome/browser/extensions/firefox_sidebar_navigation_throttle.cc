// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/firefox_sidebar_navigation_throttle.h"

#include <memory>
#include <string_view>
#include <utility>

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/memory/weak_ptr.h"
#include "base/strings/string_util.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/browser/extensions/api/sidebar_action/firefox_sidebars.h"
#include "chrome/browser/extensions/window_controller.h"
#include "chrome/browser/profiles/profile.h"
#include "content/public/browser/frame_tree_node_id.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/navigation_throttle_registry.h"
#include "content/public/browser/page_navigator.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/site_instance.h"
#include "content/public/browser/web_contents.h"
#include "extensions/browser/extension_host.h"
#include "extensions/browser/extension_host_registry.h"
#include "extensions/common/constants.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/firefox_web_popup.h"
#include "extensions/common/manifest_handlers/incognito_info.h"
#include "extensions/common/mojom/view_type.mojom.h"
#include "ui/base/window_open_disposition.h"
#include "url/gurl.h"

namespace extensions {

namespace {

bool IsSidebar(const ExtensionHost& host) {
  return host.extension_host_type() == mojom::ViewType::kExtensionSidePanel;
}

// The host of the Firefox add-on's sidebar or popup that `handle` navigates, or
// null.
ExtensionHost* GetSidebarOrPopup(content::NavigationHandle& handle) {
  content::WebContents* const contents = handle.GetWebContents();
  ExtensionHost* const host =
      ExtensionHostRegistry::Get(contents->GetBrowserContext())
          ->GetExtensionHostForPrimaryMainFrame(
              contents->GetPrimaryMainFrame());
  // The add-on is null once it has unloaded.
  return host && host->extension() && IsFirefoxAddOn(*host->extension()) &&
                 (IsSidebar(*host) || host->extension_host_type() ==
                                          mojom::ViewType::kExtensionPopup)
             ? host
             : nullptr;
}

std::string_view WithoutWww(std::string_view host) {
  return base::RemovePrefix(host, "www.").value_or(host);
}

// Whether `handle` is a click on a link without a target to another host.
bool IsLinkToOtherHost(content::NavigationHandle& handle) {
  if (!handle.WasInitiatedByLinkClick()) {
    return false;
  }
  // With a target, the link is in another frame than the one it navigates.
  content::RenderFrameHost* const frame =
      content::RenderFrameHost::FromID(handle.GetPreviousRenderFrameHostId());
  if (!frame || handle.GetInitiatorFrameToken() != frame->GetFrameToken()) {
    return false;
  }
  const std::string_view from = frame->GetLastCommittedURL().host();
  const std::string_view to = handle.GetURL().host();
  return !from.empty() && !to.empty() && WithoutWww(from) != WithoutWww(to);
}

void OpenUrl(base::WeakPtr<content::WebContents> contents,
             content::OpenURLParams params) {
  if (contents) {
    contents->OpenURL(std::move(params), /*navigation_handle_callback=*/{});
  }
}

}  // namespace

// static
void FirefoxSidebarNavigationThrottle::MaybeCreateAndAdd(
    content::NavigationThrottleRegistry& registry) {
  if (GetSidebarOrPopup(registry.GetNavigationHandle())) {
    registry.AddThrottle(
        std::make_unique<FirefoxSidebarNavigationThrottle>(registry));
  }
}

FirefoxSidebarNavigationThrottle::FirefoxSidebarNavigationThrottle(
    content::NavigationThrottleRegistry& registry)
    : content::NavigationThrottle(registry) {}

FirefoxSidebarNavigationThrottle::~FirefoxSidebarNavigationThrottle() = default;

content::NavigationThrottle::ThrottleCheckResult
FirefoxSidebarNavigationThrottle::WillStartRequest() {
  ExtensionHost* const host = GetSidebarOrPopup(*navigation_handle());
  if (!host) {
    return PROCEED;
  }
  if (IsLinkToOtherHost(*navigation_handle())) {
    OpenTab(*host);
    return CANCEL_AND_IGNORE;
  }
  return IsSidebar(*host) ? CheckProfile(*host) : PROCEED;
}

content::NavigationThrottle::ThrottleCheckResult
FirefoxSidebarNavigationThrottle::WillRedirectRequest() {
  ExtensionHost* const host = GetSidebarOrPopup(*navigation_handle());
  return host && IsSidebar(*host) ? CheckProfile(*host) : PROCEED;
}

const char* FirefoxSidebarNavigationThrottle::GetNameForLogging() {
  return "FirefoxSidebarNavigationThrottle";
}

void FirefoxSidebarNavigationThrottle::OpenTab(const ExtensionHost& host) {
  content::NavigationHandle& handle = *navigation_handle();
  // Neither view has a popup blocker, so a website's script, in a frame of the
  // add-on's page too, may not click a link without the user.
  if (!handle.HasUserGesture() &&
      handle.GetInitiatorOrigin() != host.extension()->origin()) {
    return;
  }
  content::OpenURLParams params =
      content::OpenURLParams::FromNavigationHandle(&handle);
  params.frame_tree_node_id = content::FrameTreeNodeId();
  params.disposition = WindowOpenDisposition::kNewForegroundTab;
  // In a private window the page can be in the normal profile, the tab isn't.
  params.source_site_instance = nullptr;
  // Not now: a new active tab can give the sidebar another page, and closes the
  // popup, which would delete this navigation.
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(&OpenUrl, handle.GetWebContents()->GetWeakPtr(),
                                std::move(params)));
}

content::NavigationThrottle::ThrottleCheckResult
FirefoxSidebarNavigationThrottle::CheckProfile(ExtensionHost& host) {
  content::NavigationHandle& handle = *navigation_handle();
  WindowController* const window = host.GetExtensionWindowController();
  if (!handle.IsInPrimaryMainFrame() || !window ||
      !window->profile()->IsOffTheRecord()) {
    return PROCEED;
  }

  // The same choice as CreateViewHostForIncognito()'s
  // (extension_view_host_factory.cc), so the sidebar that opens anew stays.
  const GURL& url = handle.GetURL();
  const bool is_website = IsFirefoxWebSidebar(*host.extension(), url);
  if (!is_website && !url.SchemeIs(kExtensionScheme)) {
    return PROCEED;
  }
  const bool is_private =
      is_website || IncognitoInfo::IsSplitMode(host.extension());
  if (is_private == host.browser_context()->IsOffTheRecord()) {
    return PROCEED;
  }
  // The sidebar opens anew with a GET, which a form's POST can't become.
  if (!handle.IsPost()) {
    FirefoxSidebars::Get(host.browser_context())
        ->OpenInOtherProfile(host.extension_id(), window->GetWindowId(), url);
  }
  return CANCEL_AND_IGNORE;
}

}  // namespace extensions
