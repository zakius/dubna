// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_FIREFOX_ACTIVE_TAB_DOCUMENT_H_
#define EXTENSIONS_BROWSER_FIREFOX_ACTIVE_TAB_DOCUMENT_H_

#include "extensions/common/extension_id.h"

namespace content {
class WebContents;
}

namespace extensions {

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): the page a Firefox
// add-on's activeTab was granted on, for the tab url that Firefox's activeTab
// gives (chrome/browser/extensions/api/tabs/firefox_active_tab_url.h).
// Firefox drops activeTab at the next navigation, and so does
// ActiveTabPermissionGranter::DidFinishNavigation() for a Firefox add-on. But
// that comes after the commit, while tabs.onUpdated already reports the new
// page. So the url follows the document, not the grant. Called where
// ActiveTabPermissionGranter grants.
void RecordFirefoxActiveTabDocument(content::WebContents& contents,
                                    const Extension& extension);

// Whether `contents`' current main document is one that activeTab was
// granted on for `extension_id`.
bool IsFirefoxActiveTabDocument(content::WebContents& contents,
                                const ExtensionId& extension_id);

}  // namespace extensions

#endif  // EXTENSIONS_BROWSER_FIREFOX_ACTIVE_TAB_DOCUMENT_H_
