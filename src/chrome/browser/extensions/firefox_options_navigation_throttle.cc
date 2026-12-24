// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/firefox_options_navigation_throttle.h"

#include <memory>
#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/memory/weak_ptr.h"
#include "base/task/sequenced_task_runner.h"
#include "content/public/browser/frame_tree_node_id.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/navigation_throttle_registry.h"
#include "content/public/browser/page_navigator.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/browser/guest_view/extension_options/extension_options_guest.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "ui/base/window_open_disposition.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace extensions {

namespace {

// The Firefox add-on whose options page `handle` navigates. Null for another
// navigation, the one that loads the options page first among them.
const Extension* GetAddOn(content::NavigationHandle& handle) {
  if (!handle.IsInPrimaryMainFrame() ||
      !ExtensionOptionsGuest::FromNavigationHandle(&handle)) {
    return nullptr;
  }
  content::WebContents* const contents = handle.GetWebContents();
  const Extension* const extension =
      ExtensionRegistry::Get(contents->GetBrowserContext())
          ->enabled_extensions()
          .GetByID(std::string(
              contents->GetPrimaryMainFrame()->GetLastCommittedURL().host()));
  return extension && IsFirefoxAddOn(*extension) ? extension : nullptr;
}

void OpenUrl(base::WeakPtr<content::WebContents> contents,
             content::OpenURLParams params) {
  if (contents) {
    contents->OpenURL(std::move(params), /*navigation_handle_callback=*/{});
  }
}

}  // namespace

// static
void FirefoxOptionsNavigationThrottle::MaybeCreateAndAdd(
    content::NavigationThrottleRegistry& registry) {
  if (GetAddOn(registry.GetNavigationHandle())) {
    registry.AddThrottle(
        std::make_unique<FirefoxOptionsNavigationThrottle>(registry));
  }
}

FirefoxOptionsNavigationThrottle::FirefoxOptionsNavigationThrottle(
    content::NavigationThrottleRegistry& registry)
    : content::NavigationThrottle(registry) {}

FirefoxOptionsNavigationThrottle::~FirefoxOptionsNavigationThrottle() = default;

content::NavigationThrottle::ThrottleCheckResult
FirefoxOptionsNavigationThrottle::WillStartRequest() {
  content::NavigationHandle& handle = *navigation_handle();
  const Extension* const extension = GetAddOn(handle);
  if (!extension || !handle.GetURL().SchemeIsHTTPOrHTTPS()) {
    return PROCEED;
  }
  // The dialog has no popup blocker, so a website in a frame of the options
  // page may not open a tab without the user.
  if (!handle.HasUserGesture() &&
      handle.GetInitiatorOrigin() != extension->origin()) {
    return CANCEL_AND_IGNORE;
  }
  content::OpenURLParams params =
      content::OpenURLParams::FromNavigationHandle(&handle);
  params.frame_tree_node_id = content::FrameTreeNodeId();
  params.disposition = WindowOpenDisposition::kNewForegroundTab;
  params.source_site_instance = nullptr;
  // Not now, while this navigation starts: the new tab hides the dialog's page.
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(&OpenUrl, handle.GetWebContents()->GetWeakPtr(),
                                std::move(params)));
  return CANCEL_AND_IGNORE;
}

const char* FirefoxOptionsNavigationThrottle::GetNameForLogging() {
  return "FirefoxOptionsNavigationThrottle";
}

}  // namespace extensions
