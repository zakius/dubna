// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_RESOURCE_COORDINATOR_FIREFOX_KEPT_TAB_H_
#define CHROME_BROWSER_RESOURCE_COORDINATOR_FIREFOX_KEPT_TAB_H_

namespace content {
class WebContents;
}  // namespace content

namespace resource_coordinator {

// Firefox add-ons (dubna's webextensions/README.md): a tab that a Firefox
// add-on discards stays the same tab with the same ID, as in Firefox. On
// desktop, Chromium puts a new WebContents, so a new tab ID, in a discarded
// tab's place, unless its feature WebContentsDiscard is on. These make it
// discard one tab as with that feature.

// From now on, a discard of the tab `contents` keeps its WebContents.
void KeepTabWhenDiscarded(content::WebContents& contents);

bool KeepsTabWhenDiscarded(const content::WebContents& contents);

}  // namespace resource_coordinator

#endif  // CHROME_BROWSER_RESOURCE_COORDINATOR_FIREFOX_KEPT_TAB_H_
