// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/firefox_amo_user_agent.h"

#include <optional>
#include <string>

#include "base/strings/strcat.h"
#include "build/build_config.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/reload_type.h"
#include "content/public/browser/web_contents.h"
#include "extensions/common/firefox_user_agent.h"
#include "extensions/common/firefox_version.h"
#include "net/http/http_request_headers.h"
#include "third_party/blink/public/common/user_agent/user_agent_metadata.h"
#include "url/gurl.h"

namespace extensions {

namespace {

constexpr char kAmoHost[] = "addons.mozilla.org";

bool IsAmo(const GURL& url) {
  return url.host() == kAmoHost;
}

#if BUILDFLAG(IS_ANDROID)
// The page of Multi-Account Containers, in any language. AMO lists the add-on
// for desktop Firefox only, as Firefox for Android has no containers.
bool IsContainersAddOnPage(const GURL& url) {
  return url.path().find("/addon/multi-account-containers") !=
         std::string::npos;
}
#endif

// The user agent for a navigation to `url` on AMO.
std::string UserAgentFor(const GURL& url) {
#if BUILDFLAG(IS_ANDROID)
  // tennessine has containers, so it asks for the page as Firefox for Android's
  // "Desktop site" does, and AMO shows its button.
  if (IsContainersAddOnPage(url)) {
    const std::string version = FirefoxAppVersion();
    return base::StrCat({"Mozilla/5.0 (X11; Linux x86_64; rv:", version,
                         ") Gecko/20100101 Firefox/", version});
  }
#endif
  return FirefoxUserAgent();
}

// Ours, also one that an older version set and a restored session kept.
bool IsFirefoxUserAgent(const std::string& user_agent) {
  return user_agent.find(" Firefox/") != std::string::npos;
}

}  // namespace

FirefoxAmoUserAgent::FirefoxAmoUserAgent(content::WebContents* web_contents)
    : content::WebContentsObserver(web_contents),
      content::WebContentsUserData<FirefoxAmoUserAgent>(*web_contents) {}

FirefoxAmoUserAgent::~FirefoxAmoUserAgent() = default;

void FirefoxAmoUserAgent::DidStartNavigation(
    content::NavigationHandle* navigation) {
  if (!navigation->IsInPrimaryMainFrame() || navigation->IsSameDocument()) {
    return;
  }
  const blink::UserAgentOverride& current =
      web_contents()->GetUserAgentOverride();
  if (IsAmo(navigation->GetURL())) {
    if (navigation->IsPageActivation()) {
      return;
    }
    if (!IsFirefoxUserAgent(current.ua_string_override)) {
      replaced_override_ = current;
    }
    // No metadata: Firefox sends no user agent client hints.
    blink::UserAgentOverride ua_override;
    ua_override.ua_string_override = UserAgentFor(navigation->GetURL());
    web_contents()->SetUserAgentOverride(ua_override, false);
    navigation->SetIsOverridingUserAgent(true);
  } else if (IsFirefoxUserAgent(current.ua_string_override)) {
    if (navigation->IsPrerenderedPageActivation()) {
      // A new override now would cancel the prerender that activates, which
      // has Firefox's; the next navigation puts it back.
      return;
    }
    if (!replaced_override_.ua_string_override.empty()) {
      // Android's override is the desktop site's user agent, which "Desktop
      // site" picks for a navigation with SetIsOverridingUserAgent(). It
      // comes back, also for a page that the back-forward cache restores.
      web_contents()->SetUserAgentOverride(replaced_override_, false);
      // The request's header was made with Firefox's override. A request
      // that overrides gets it again from the override put back.
      std::optional<std::string> header =
          navigation->IsPageActivation()
              ? std::nullopt
              : navigation->GetRequestHeaders().GetHeader(
                    net::HttpRequestHeaders::kUserAgent);
      if (header && IsFirefoxUserAgent(*header)) {
        navigation->SetIsOverridingUserAgent(true);
      }
    } else if (!navigation->IsPageActivation()) {
      // A navigation inherits the override from the page it leaves.
      navigation->SetIsOverridingUserAgent(false);
    }
  }
}

void FirefoxAmoUserAgent::DidFinishNavigation(
    content::NavigationHandle* navigation) {
  if (!navigation->IsInPrimaryMainFrame() || !navigation->HasCommitted() ||
      navigation->IsSameDocument() || navigation->IsErrorPage() ||
      navigation->IsPost() || !IsAmo(navigation->GetURL())) {
    return;
  }
  // The user agent is chosen when a navigation starts, so a redirect onto
  // AMO, or an activated prerender, can commit AMO's page with Chromium's.
  // That page loads again, with Firefox's, unless another navigation has
  // started. A redirect away from AMO keeps Firefox's user agent: loading
  // its page again would repeat a request that may be single-use.
  content::NavigationController& controller = web_contents()->GetController();
  const bool firefox =
      controller.GetLastCommittedEntry()->GetIsOverridingUserAgent() &&
      IsFirefoxUserAgent(
          web_contents()->GetUserAgentOverride().ua_string_override);
  if (!firefox && !controller.GetPendingEntry()) {
    controller.Reload(content::ReloadType::NORMAL, false);
  }
}

WEB_CONTENTS_USER_DATA_KEY_IMPL(FirefoxAmoUserAgent);

}  // namespace extensions
