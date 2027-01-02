// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/ui/tabs/firefox_tab_settings.h"

#include <utility>

#include "base/time/time.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/common/webui_url_constants.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/web_contents.h"
#include "ui/events/event.h"
#include "url/gurl.h"
#include "url/url_constants.h"

namespace {

using ui::mojom::WindowOpenDisposition;

constexpr char kOpenBookmarks[] =
    "firefox_add_ons.browser_settings.openBookmarksInNewTabs";
constexpr char kOpenUrlbarResults[] =
    "firefox_add_ons.browser_settings.openUrlbarResultsInNewTabs";
constexpr char kCloseTabs[] =
    "firefox_add_ons.browser_settings.closeTabsByDoubleClick";

// Firefox's tab.isEmpty: a new tab, which has nothing to go back or forward to
// and isn't a page's pop-up. An add-on's new tab page has Chromium's address
// too.
bool IsEmptyTab(content::WebContents* tab) {
  if (!tab || tab->HasOpener() || tab->GetController().CanGoBack() ||
      tab->GetController().CanGoForward()) {
    return false;
  }
  const GURL& url = tab->GetVisibleURL();
  return url.is_empty() || url.IsAboutBlank() ||
         url == GURL(chrome::kChromeUINewTabURL) ||
         url == GURL(chrome::kChromeUINewTabPageURL);
}

}  // namespace

WindowOpenDisposition FirefoxBookmarkDisposition(
    BrowserWindowInterface* browser,
    const GURL& url,
    WindowOpenDisposition disposition) {
  if (!browser || disposition != WindowOpenDisposition::kCurrentTab ||
      url.SchemeIs(url::kJavaScriptScheme) ||
      !browser->GetProfile()->GetPrefs()->GetBoolean(kOpenBookmarks) ||
      IsEmptyTab(browser->GetTabStripModel()->GetActiveWebContents())) {
    return disposition;
  }
  return WindowOpenDisposition::kNewForegroundTab;
}

WindowOpenDisposition FirefoxUrlbarDisposition(
    const PrefService& prefs,
    content::WebContents* active_tab,
    WindowOpenDisposition disposition) {
  if (!prefs.GetBoolean(kOpenUrlbarResults)) {
    return disposition;
  }
  switch (disposition) {
    case WindowOpenDisposition::kCurrentTab:
      return IsEmptyTab(active_tab) ? disposition
                                    : WindowOpenDisposition::kNewForegroundTab;
    case WindowOpenDisposition::kNewForegroundTab:
    case WindowOpenDisposition::kNewBackgroundTab:
      return WindowOpenDisposition::kCurrentTab;
    default:
      return disposition;
  }
}

void FirefoxTabDoubleClick::OnMousePressed(const ui::MouseEvent& event,
                                           bool is_active) {
  const int clicks = event.IsOnlyLeftMouseButton() ? event.GetClickCount() : 0;
  // Chromium counts the clicks by their place on the screen. The first may have
  // been on another tab, whose close button moved this one under the pointer.
  is_double_click_ = clicks == 2 && was_active_ &&
                     event.time_stamp() - first_press_ < base::Seconds(1);
  was_active_ = clicks == 1 && is_active;
  first_press_ = event.time_stamp();
}

bool FirefoxTabDoubleClick::ClosesTab(const ui::MouseEvent& event,
                                      BrowserWindowInterface* browser) {
  return std::exchange(is_double_click_, false) &&
         event.IsOnlyLeftMouseButton() &&
         browser->GetProfile()->GetPrefs()->GetBoolean(kCloseTabs);
}
