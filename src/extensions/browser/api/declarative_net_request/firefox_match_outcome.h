// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_API_DECLARATIVE_NET_REQUEST_FIREFOX_MATCH_OUTCOME_H_
#define EXTENSIONS_BROWSER_API_DECLARATIVE_NET_REQUEST_FIREFOX_MATCH_OUTCOME_H_

#include "extensions/common/api/declarative_net_request.h"

class GURL;

namespace content {
class BrowserContext;
}  // namespace content

namespace extensions {

class Extension;

namespace declarative_net_request {

struct RequestParams;

// Firefox add-ons (dubna's webextensions/README.md): what Firefox's
// declarativeNetRequest.testMatchOutcome() gives `caller`, an add-on that
// IsFirefoxAddOn() names, for the request to `url` by `initiator` that `params`
// describes: the rules that apply before the request is sent.
//
// With `include_other_extensions` it matches the rules of all extensions, the
// one updated last first, and a rule of another one comes with its
// `extensionId`, a Firefox add-on's Gecko ID. Otherwise it matches `caller`'s
// rules alone.
//
// As in Firefox, a rule that blocks or redirects is the only match, and
// otherwise every allowAllRequests and modifyHeaders rule is one, where
// Chromium gives either. An extension that may not change the request, by the
// checks of a real one (RulesetManager), has no match. Neither has a request to
// a `url` that isn't http(s) or ws(s), or by a page whose requests Firefox
// shows no add-on, such as one of the browser. `initiator` is empty when the
// test names none.
api::declarative_net_request::TestMatchOutcomeResult FirefoxMatchOutcome(
    content::BrowserContext* browser_context,
    const Extension& caller,
    const GURL& url,
    const GURL& initiator,
    int tab_id,
    api::declarative_net_request::ResourceType type,
    const RequestParams& params,
    bool include_other_extensions);

}  // namespace declarative_net_request
}  // namespace extensions

#endif  // EXTENSIONS_BROWSER_API_DECLARATIVE_NET_REQUEST_FIREFOX_MATCH_OUTCOME_H_
