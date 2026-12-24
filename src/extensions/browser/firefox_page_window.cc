// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/firefox_page_window.h"

#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "extensions/browser/extension_web_contents_observer.h"
#include "extensions/browser/view_type_utils.h"
#include "extensions/common/constants.h"
#include "extensions/common/extension.h"
#include "extensions/common/mojom/view_type.mojom.h"
#include "url/origin.h"

namespace extensions {

// Chrome's observer knows the windows: chrome/browser/extensions/
// firefox_page_window.cc.
FirefoxPageWindow ExtensionWebContentsObserver::GetFirefoxPageWindow(
    const Extension& extension) {
  return FirefoxPageWindow();
}

FirefoxPageWindow GetFirefoxPageWindow(content::WebContents& web_contents,
                                       const Extension& extension) {
  ExtensionWebContentsObserver* observer =
      ExtensionWebContentsObserver::GetForWebContents(&web_contents);
  return observer ? observer->GetFirefoxPageWindow(extension)
                  : FirefoxPageWindow();
}

std::optional<base::DictValue> FirefoxSenderWindow(
    content::WebContents& web_contents,
    const Extension& extension) {
  const int window_id = GetFirefoxPageWindow(web_contents, extension).window_id;
  if (window_id < 0) {
    return std::nullopt;
  }
  return base::DictValue().Set("windowId", window_id);
}

content::WebContents* FirefoxPageContents(content::RenderFrameHost& host) {
  // A guest can be a website's page too, such as a sign-in page, which stays
  // outside tabs.
  if (GetViewType(&host) == mojom::ViewType::kExtensionGuest &&
      host.GetLastCommittedOrigin().scheme() == kExtensionScheme) {
    return content::WebContents::FromRenderFrameHost(
        host.GetOutermostMainFrameOrEmbedder());
  }
  return content::WebContents::FromRenderFrameHost(&host);
}

}  // namespace extensions
