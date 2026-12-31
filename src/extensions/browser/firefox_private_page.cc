// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/firefox_private_page.h"

#include <memory>

#include "base/supports_user_data.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "extensions/browser/extension_util.h"
#include "extensions/browser/extension_web_contents_observer.h"
#include "extensions/browser/extensions_browser_client.h"
#include "extensions/common/constants.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "url/gurl.h"

namespace extensions {

namespace {

// The address is the key of the mark, which holds nothing itself.
const char kMarkKey = 0;

}  // namespace

void MarkFirefoxPrivatePage(content::WebContents& web_contents) {
  web_contents.SetUserData(&kMarkKey,
                           std::make_unique<base::SupportsUserData::Data>());
}

bool IsFirefoxPrivatePage(content::RenderFrameHost* frame) {
  content::WebContents* const web_contents =
      frame ? content::WebContents::FromRenderFrameHost(frame) : nullptr;
  if (!web_contents || !web_contents->GetUserData(&kMarkKey)) {
    return false;
  }
  const Extension* const extension =
      ExtensionWebContentsObserver::GetForWebContents(web_contents)
          ->GetExtensionFromFrame(frame, /*verify_url=*/false);
  return extension && IsFirefoxAddOn(*extension) &&
         util::CanCrossIncognito(extension, web_contents->GetBrowserContext());
}

bool OpensInFirefoxPrivateTab(const Extension* extension,
                              const GURL& url,
                              content::BrowserContext* context) {
  return extension && IsFirefoxAddOn(*extension) &&
         url.SchemeIs(kExtensionScheme) && url.GetHost() == extension->id() &&
         util::IsIncognitoEnabled(extension, context);
}

content::BrowserContext* GetFirefoxPrivateProfile(
    const Extension& extension,
    content::BrowserContext* context) {
  ExtensionsBrowserClient* const client = ExtensionsBrowserClient::Get();
  return IsFirefoxAddOn(extension) &&
                 util::CanCrossIncognito(&extension, context) &&
                 client->HasOffTheRecordContext(context)
             ? client->GetOffTheRecordContext(context)
             : nullptr;
}

content::BrowserContext* GetFirefoxFunctionContext(
    const Extension* extension,
    std::string_view name,
    content::BrowserContext* context) {
  if (!context->IsOffTheRecord() || !extension || !IsFirefoxAddOn(*extension) ||
      !util::CanCrossIncognito(extension, context)) {
    return context;
  }
  const bool runs_in_normal_profile =
      name.starts_with("tabs.") || name.starts_with("tabGroups.") ||
      (name.starts_with("windows.") && name != "windows.create") ||
      (name.starts_with("downloads.") && name != "downloads.download") ||
      name.starts_with("sessions.") || name == "cookies.getAllCookieStores";
  return runs_in_normal_profile
             ? ExtensionsBrowserClient::Get()->GetOriginalContext(context)
             : context;
}

}  // namespace extensions
