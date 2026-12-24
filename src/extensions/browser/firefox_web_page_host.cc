// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/firefox_web_page_host.h"

#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "extensions/browser/extension_host.h"
#include "extensions/browser/extension_web_contents_observer.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/firefox_web_popup.h"
#include "extensions/common/mojom/frame.mojom.h"
#include "extensions/common/mojom/view_type.mojom.h"
#include "url/gurl.h"
#include "url/origin.h"
#include "url/scheme_host_port.h"

namespace extensions {

bool ShowsFirefoxWebPage(const ExtensionHost& host) {
  const Extension* extension = host.extension();
  if (!extension || !IsFirefoxAddOn(*extension)) {
    return false;
  }
  // The host is going away: its page, while it closes, still asks for its title
  // in the media controls. It can't be told whose page that is, so it gets
  // nothing of the add-on's.
  if (!host.host_contents()) {
    return true;
  }
  // The origin, not the URL: a site's page can be a blob: one too. A sandboxed
  // page, the add-on's or a site's, has the origin it comes from as precursor.
  url::SchemeHostPort page = host.host_contents()
                                 ->GetPrimaryMainFrame()
                                 ->GetLastCommittedOrigin()
                                 .GetTupleOrPrecursorTupleIfOpaque();
  if (!page.IsValid()) {
    // Nothing has loaded yet.
    page = url::SchemeHostPort(host.initial_url());
  }
  return page != url::SchemeHostPort(extension->url());
}

bool MayGoToFirefoxWebPage(const ExtensionHost& host) {
  const Extension* extension = host.extension();
  return ShowsFirefoxWebPage(host) ||
         (extension && IsFirefoxAddOn(*extension) &&
          host.extension_host_type() == mojom::ViewType::kExtensionSidePanel);
}

void NotifyFirefoxWebPopup(ExtensionHost& host,
                           content::NavigationHandle& navigation) {
  const Extension* extension = host.extension();
  if (!extension || !navigation.IsInPrimaryMainFrame() ||
      !IsFirefoxWebPopup(*extension, navigation.GetURL())) {
    return;
  }
  mojom::LocalFrame* frame =
      ExtensionWebContentsObserver::GetForWebContents(host.host_contents())
          ->GetLocalFrame(navigation.GetRenderFrameHost());
  if (frame) {
    frame->NotifyRenderViewType(mojom::ViewType::kExtensionPopup);
  }
}

}  // namespace extensions
