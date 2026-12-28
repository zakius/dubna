// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/identity/firefox_identity.h"

#include <memory>
#include <string>

#include "base/supports_user_data.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/navigation_throttle.h"
#include "content/public/browser/navigation_throttle_registry.h"
#include "content/public/browser/web_contents.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_gecko_id.h"
#include "extensions/common/manifest.h"
#include "net/base/url_util.h"

namespace extensions {
namespace {

const char kFlowKey = 0;
const char kCaughtKey = 0;

struct Flow : base::SupportsUserData::Data {
  explicit Flow(const GURL& url) : callback(url) {}
  const GURL callback;
};

// WebAuthFlow deletes its window asynchronously. Cancelling here prevents
// even the first request (or FollowRedirect) while that deletion is pending.
// DidRedirectNavigation alone is too late to cancel a redirect.
class FirefoxIdentityThrottle : public content::NavigationThrottle {
 public:
  FirefoxIdentityThrottle(content::NavigationThrottleRegistry& registry,
                          const GURL& callback)
      : NavigationThrottle(registry), callback_(callback) {}

  const char* GetNameForLogging() override { return "FirefoxIdentityThrottle"; }

  ThrottleCheckResult WillStartRequest() override { return CheckCallback(); }
  ThrottleCheckResult WillRedirectRequest() override { return CheckCallback(); }

 private:
  ThrottleCheckResult CheckCallback() {
    auto& handle = *navigation_handle();
    const GURL& url = handle.GetURL();
    if (url.spec().starts_with(callback_.spec())) {
      handle.SetUserData(&kCaughtKey,
                         std::make_unique<base::SupportsUserData::Data>());
      return CANCEL_AND_IGNORE;
    }
    // Never follow another add-on's redirect, or a malformed callback.
    if (url.DomainIs("allizom.org")) {
      return CANCEL;
    }
    return PROCEED;
  }

  const GURL callback_;
};

}  // namespace

const char* InitFirefoxRedirect(const Extension& extension,
                                const GURL& provider,
                                GURL& callback) {
  // An unsigned add-on can claim any ID and keep running while a signed
  // update waits. Only the running package's own flags prove its signature.
  if (!(extension.creation_flags() & Extension::SIGNED_FIREFOX_XPI)) {
    return "Sign-in requires a signed Firefox add-on";
  }
  const GURL base(FirefoxRedirectUrl(*extension.manifest()->value()));
  std::string uri;
  net::GetValueForKeyInQuery(provider, "redirect_uri", &uri);
  callback = uri.empty() ? base : GURL(uri);
  if (!callback.is_valid()) {
    return "redirect_uri is invalid";
  }
  const GURL loopback("http://127.0.0.1/mozoauth2/" +
                      std::string(base.host().substr(0, 40)));
  if (!callback.spec().starts_with(base.spec()) &&
      !callback.spec().starts_with(loopback.spec())) {
    return "redirect_uri not allowed";
  }
  return nullptr;
}

void WatchFirefoxRedirect(content::WebContents& contents, const GURL& callback) {
  // DidStartNavigation runs before the navigation throttles are registered.
  if (!contents.GetUserData(&kFlowKey)) {
    contents.SetUserData(&kFlowKey, std::make_unique<Flow>(callback));
  }
}

void AddFirefoxIdentityThrottle(content::NavigationThrottleRegistry& registry) {
  auto& handle = registry.GetNavigationHandle();
  if (!handle.IsInPrimaryMainFrame()) {
    return;
  }
  auto* flow = static_cast<Flow*>(
      handle.GetWebContents()->GetUserData(&kFlowKey));
  if (flow) {
    registry.AddThrottle(
        std::make_unique<FirefoxIdentityThrottle>(registry, flow->callback));
  }
}

bool CaughtFirefoxRedirect(content::NavigationHandle& handle) {
  return handle.GetUserData(&kCaughtKey) != nullptr;
}

}  // namespace extensions
