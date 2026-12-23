// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/web_navigation/firefox_web_navigation.h"

#include <optional>

#include "base/functional/bind.h"
#include "base/values.h"
#include "chrome/browser/extensions/api/web_navigation/web_navigation_api_constants.h"
#include "chrome/browser/renderer_host/chrome_navigation_ui_data.h"
#include "content/public/browser/navigation_handle.h"
#include "extensions/browser/event_router.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/common/constants.h"
#include "extensions/common/extension.h"
#include "extensions/common/extension_id.h"
#include "extensions/common/extension_set.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/mojom/context_type.mojom.h"
#include "extensions/common/mojom/event_dispatcher.mojom.h"
#include "url/gurl.h"

namespace extensions {

namespace {

// The Firefox add-on that `url` is a page of, or null.
const Extension* FindFirefoxAddOn(const GURL& url,
                                  content::BrowserContext* context) {
  if (!url.SchemeIs(kExtensionScheme)) {
    return nullptr;
  }
  const Extension* extension =
      ExtensionRegistry::Get(context)
          ->enabled_extensions()
          .GetExtensionOrAppByURL(url, /*include_guid=*/true);
  return extension && IsFirefoxAddOn(*extension) ? extension : nullptr;
}

// Event::WillDispatchCallbacks:

bool IsForExtension(const ExtensionId& id,
                    content::BrowserContext* context,
                    mojom::ContextType context_type,
                    const Extension* extension,
                    const base::DictValue* listener_filter,
                    std::optional<base::ListValue>& event_args_out,
                    mojom::EventFilteringInfoPtr& event_filtering_info_out,
                    bool* dispatch_separate_event_out) {
  return extension && extension->id() == id;
}

bool GiveBookmarkTransition(
    const base::ListValue& firefox_args,
    content::BrowserContext* context,
    mojom::ContextType context_type,
    const Extension* extension,
    const base::DictValue* listener_filter,
    std::optional<base::ListValue>& event_args_out,
    mojom::EventFilteringInfoPtr& event_filtering_info_out,
    bool* dispatch_separate_event_out) {
  if (extension && IsFirefoxAddOn(*extension)) {
    event_args_out = firefox_args.Clone();
  }
  return true;
}

}  // namespace

bool IsFirefoxAddOnPage(const GURL& url, content::BrowserContext* context) {
  return FindFirefoxAddOn(url, context) != nullptr;
}

bool IsFirefoxAddOnsOwnPage(const Extension* extension, const GURL& url) {
  return extension && IsFirefoxAddOn(*extension) &&
         extension->origin().IsSameOriginWith(url);
}

void LimitToFirefoxAddOn(const GURL& url, Event& event) {
  if (const Extension* add_on =
          FindFirefoxAddOn(url, event.restrict_to_browser_context)) {
    event.will_dispatch_callback =
        base::BindRepeating(&IsForExtension, add_on->id());
  }
}

void SetFirefoxBookmarkTransition(content::NavigationHandle& navigation,
                                  Event& event) {
  auto* ui_data =
      static_cast<ChromeNavigationUIData*>(navigation.GetNavigationUIData());
  if (!ui_data || !ui_data->bookmark_id()) {
    return;
  }
  base::ListValue args = event.args().Clone();
  args[0].GetDict().Set(web_navigation_api_constants::kTransitionTypeKey,
                        "auto_bookmark");
  event.will_dispatch_callback =
      base::BindRepeating(&GiveBookmarkTransition, std::move(args));
}

}  // namespace extensions
