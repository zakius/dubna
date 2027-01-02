// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_UI_TABS_FIREFOX_TAB_SETTINGS_H_
#define CHROME_BROWSER_UI_TABS_FIREFOX_TAB_SETTINGS_H_

#include "base/time/time.h"
#include "ui/base/mojom/window_open_disposition.mojom-shared.h"

class BrowserWindowInterface;
class GURL;
class PrefService;

namespace content {
class WebContents;
}

namespace ui {
class MouseEvent;
}

// Firefox add-ons (dubna's webextensions/README.md): what Firefox's
// browserSettings do to tabs. Only an add-on turns one on, in the pref that
// firefox_stored_settings.h registers.

// openBookmarksInNewTabs: where the bookmark `url` opens that the user opens
// with `disposition`. A bookmark that would take the place of the page in
// `browser`'s active tab opens in a new tab, but not a bookmarklet, which works
// on that page. `browser` may be null.
ui::mojom::WindowOpenDisposition FirefoxBookmarkDisposition(
    BrowserWindowInterface* browser,
    const GURL& url,
    ui::mojom::WindowOpenDisposition disposition);

// openUrlbarResultsInNewTabs: where an address bar result opens that the user
// opens with `disposition`. Enter and Alt+Enter change places, and an empty
// `active_tab` takes the result of both.
ui::mojom::WindowOpenDisposition FirefoxUrlbarDisposition(
    const PrefService& prefs,
    content::WebContents* active_tab,
    ui::mojom::WindowOpenDisposition disposition);

// closeTabsByDoubleClick, for one tab's view. As in Firefox, only a tab that
// was active before the first click closes, when the button goes up again.
class FirefoxTabDoubleClick {
 public:
  void OnMousePressed(const ui::MouseEvent& event, bool is_active);

  // Whether `event`, the release of a button over the tab, closes it. Reads
  // `browser`, the tab's, only after a double click: upstream's unit tests have
  // none.
  bool ClosesTab(const ui::MouseEvent& event, BrowserWindowInterface* browser);

 private:
  base::TimeTicks first_press_;
  bool was_active_ = false;
  bool is_double_click_ = false;
};

#endif  // CHROME_BROWSER_UI_TABS_FIREFOX_TAB_SETTINGS_H_
