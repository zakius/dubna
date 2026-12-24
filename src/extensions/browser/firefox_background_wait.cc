// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/firefox_background_wait.h"

#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "extensions/browser/extension_host.h"
#include "extensions/browser/extensions_browser_client.h"
#include "extensions/browser/process_manager.h"
#include "extensions/common/constants.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/manifest_handlers/background_info.h"
#include "extensions/common/manifest_handlers/incognito_info.h"
#include "extensions/common/mojom/view_type.mojom.h"
#include "url/gurl.h"

namespace extensions {

bool WaitsForFirefoxBackground(content::BrowserContext* context,
                               const Extension& extension,
                               content::RenderFrameHost* source) {
  if (!IsFirefoxAddOn(extension) ||
      !BackgroundInfo::HasPersistentBackgroundPage(&extension)) {
    return false;
  }
  // The background page of a "spanning" add-on, which private windows share, is
  // the normal profile's.
  if (!IncognitoInfo::IsSplitMode(&extension)) {
    context = ExtensionsBrowserClient::Get()->GetOriginalContext(context);
  }
  // Without a host, nothing would end the wait. The hosts exist before the
  // first tab loads a page.
  ExtensionHost* background =
      ProcessManager::Get(context)->GetBackgroundHostForExtension(
          extension.id());
  return background && !background->has_loaded_once() &&
         (!source || content::WebContents::FromRenderFrameHost(source) !=
                         background->host_contents());
}

void ExtensionHost::DOMContentLoaded(
    content::RenderFrameHost* render_frame_host) {
  if (extension_host_type() == mojom::ViewType::kExtensionBackgroundPage &&
      extension() && IsFirefoxAddOn(*extension()) &&
      render_frame_host->IsInPrimaryMainFrame() &&
      render_frame_host->GetLastCommittedURL().SchemeIs(kExtensionScheme)) {
    // The first load is over; the page's real one then changes nothing.
    DidStopLoading();
  }
}

}  // namespace extensions
