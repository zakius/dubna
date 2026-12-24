// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/web_navigation/firefox_web_navigation.h"

#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>

#include "base/functional/bind.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/values.h"
#include "chrome/browser/extensions/api/web_navigation/web_navigation_api_constants.h"
#include "chrome/browser/renderer_host/chrome_navigation_ui_data.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/navigation_handle_user_data.h"
#include "content/public/browser/reload_type.h"
#include "extensions/browser/event_router.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/common/constants.h"
#include "extensions/common/extension.h"
#include "extensions/common/extension_id.h"
#include "extensions/common/extension_set.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/mojom/context_type.mojom.h"
#include "extensions/common/mojom/event_dispatcher.mojom.h"
#include "net/base/net_errors.h"
#include "ui/base/page_transition_types.h"
#include "url/gurl.h"

namespace extensions {

namespace {

constexpr char kClientRedirect[] = "client_redirect";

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

// `only_for` is the one extension that gets the event, if it isn't for all.
bool GiveFirefoxArgs(const std::optional<ExtensionId>& only_for,
                     const base::ListValue& firefox_args,
                     content::BrowserContext* context,
                     mojom::ContextType context_type,
                     const Extension* extension,
                     const base::DictValue* listener_filter,
                     std::optional<base::ListValue>& event_args_out,
                     mojom::EventFilteringInfoPtr& event_filtering_info_out,
                     bool* dispatch_separate_event_out) {
  if (only_for && (!extension || extension->id() != *only_for)) {
    return false;
  }
  if (extension && IsFirefoxAddOn(*extension)) {
    event_args_out = firefox_args.Clone();
  }
  return true;
}

// What SetFirefoxTransition() needs to know of a navigation's start.
class NavigationStart
    : public content::NavigationHandleUserData<NavigationStart> {
 public:
  ~NavigationStart() override = default;

  bool is_client_redirect = false;
  bool is_bookmark = false;

 private:
  explicit NavigationStart(content::NavigationHandle& navigation) {}

  friend content::NavigationHandleUserData<NavigationStart>;
  NAVIGATION_HANDLE_USER_DATA_KEY_DECL();
};

NAVIGATION_HANDLE_USER_DATA_KEY_IMPL(NavigationStart);

// Gecko's error for `net_error`, an nsresult (xpcom/base/ErrorList.py).
uint32_t GeckoError(int net_error) {
  // NS_ERROR_GENERATE_FAILURE(NS_ERROR_MODULE_NETWORK, code)
  constexpr uint32_t kNetwork = 0x804B0000;
  switch (net_error) {
    case net::ERR_ABORTED:
      return kNetwork + 2;  // NS_BINDING_ABORTED
    case net::ERR_CONNECTION_REFUSED:
    case net::ERR_ADDRESS_UNREACHABLE:
      return kNetwork + 13;  // NS_ERROR_CONNECTION_REFUSED
    case net::ERR_CONNECTION_TIMED_OUT:
    case net::ERR_TIMED_OUT:
      return kNetwork + 14;  // NS_ERROR_NET_TIMEOUT
    case net::ERR_INTERNET_DISCONNECTED:
      return kNetwork + 16;  // NS_ERROR_OFFLINE
    case net::ERR_UNSAFE_PORT:
      return kNetwork + 19;  // NS_ERROR_PORT_ACCESS_NOT_ALLOWED
    case net::ERR_CONNECTION_RESET:
    case net::ERR_CONNECTION_CLOSED:
    case net::ERR_CONNECTION_ABORTED:
    case net::ERR_EMPTY_RESPONSE:
      return kNetwork + 20;  // NS_ERROR_NET_RESET
    case net::ERR_NAME_NOT_RESOLVED:
    case net::ERR_NAME_RESOLUTION_FAILED:
      return kNetwork + 30;  // NS_ERROR_UNKNOWN_HOST
    case net::ERR_TOO_MANY_REDIRECTS:
      return kNetwork + 31;  // NS_ERROR_REDIRECT_LOOP
    case net::ERR_CACHE_MISS:
      return kNetwork + 70;  // NS_ERROR_DOCUMENT_NOT_CACHED
    case net::ERR_PROXY_CONNECTION_FAILED:
    case net::ERR_SOCKS_CONNECTION_FAILED:
      return kNetwork + 72;  // NS_ERROR_PROXY_CONNECTION_REFUSED
    case net::ERR_CONTENT_LENGTH_MISMATCH:
    case net::ERR_INCOMPLETE_CHUNKED_ENCODING:
      return kNetwork + 76;  // NS_ERROR_NET_PARTIAL_TRANSFER
    case net::ERR_BLOCKED_BY_CLIENT:
      return 0x80004004;  // NS_ERROR_ABORT
    default:
      return 0x80004005;  // NS_ERROR_FAILURE
  }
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

void SetFirefoxTransition(content::NavigationHandle& navigation, Event& event) {
  const auto* start = NavigationStart::GetForNavigationHandle(navigation);
  base::ListValue args = event.args().Clone();
  base::DictValue& details = args[0].GetDict();
  base::ListValue& qualifiers =
      *details.FindList(web_navigation_api_constants::kTransitionQualifiersKey);
  if (navigation.GetParentFrameOrOuterDocument()) {
    // A child frame's type is "auto_subframe" or "manual_subframe" in both.
    if (!start || !start->is_client_redirect) {
      return;
    }
    qualifiers.EraseValue(base::Value(kClientRedirect));
    qualifiers.Insert(qualifiers.begin(), base::Value(kClientRedirect));
  } else {
    auto* ui_data =
        static_cast<ChromeNavigationUIData*>(navigation.GetNavigationUIData());
    std::string_view type;
    if ((ui_data && ui_data->bookmark_id()) || (start && start->is_bookmark)) {
      type = "auto_bookmark";
    } else if (navigation.GetReloadType() != content::ReloadType::NONE) {
      type = "reload";
      qualifiers.EraseValue(base::Value(kClientRedirect));
    } else if (navigation.GetPageTransition() &
               ui::PAGE_TRANSITION_FORWARD_BACK) {
      type = "link";
    } else {
      return;
    }
    details.Set(web_navigation_api_constants::kTransitionTypeKey, type);
  }
  event.will_dispatch_callback =
      base::BindRepeating(&GiveFirefoxArgs, std::nullopt, std::move(args));
}

void RememberFirefoxClientRedirect(content::NavigationHandle& navigation) {
  if (navigation.GetParentFrameOrOuterDocument() &&
      (navigation.GetPageTransition() & ui::PAGE_TRANSITION_CLIENT_REDIRECT)) {
    NavigationStart::GetOrCreateForNavigationHandle(navigation)
        ->is_client_redirect = true;
  }
}

void RememberFirefoxBookmark(content::NavigationHandle& navigation) {
  NavigationStart::GetOrCreateForNavigationHandle(navigation)->is_bookmark =
      true;
}

void SetFirefoxNavigationError(int net_error, const GURL& url, Event& event) {
  base::ListValue args = event.args().Clone();
  // Firefox's text (WebNavigation.sys.mjs).
  args[0].GetDict().Set(
      "error", base::StrCat({"Error code ",
                             base::NumberToString(GeckoError(net_error))}));
  std::optional<ExtensionId> only_for;
  if (const Extension* add_on =
          FindFirefoxAddOn(url, event.restrict_to_browser_context)) {
    only_for = add_on->id();
  }
  event.will_dispatch_callback =
      base::BindRepeating(&GiveFirefoxArgs, only_for, std::move(args));
}

}  // namespace extensions
