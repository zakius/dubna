// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef COMPONENTS_WEB_DISTILLER_CONTENT_BROWSER_FIREFOX_TAB_ARTICLE_H_
#define COMPONENTS_WEB_DISTILLER_CONTENT_BROWSER_FIREFOX_TAB_ARTICLE_H_

#include <memory>
#include <string>

#include "content/public/browser/web_contents_user_data.h"
#include "url/gurl.h"

namespace web_distiller {

class DistilledArticleProto;

// Firefox add-ons (dubna's webextensions/README.md): the article that a tab
// shows in reader mode after tabs.toggleReaderMode()
// (chrome/browser/extensions/api/tabs/firefox_reader_mode.h).
//
// Chromium's distiller service has one store of articles for all windows of a
// profile, private ones too, and the viewer has it load the page once more, in
// the normal windows' cookie store. So the article stays with its tab instead:
// a private window or a container shows only what its own tab had, and the
// viewer makes no request for the page.
class FirefoxTabArticle
    : public content::WebContentsUserData<FirefoxTabArticle> {
 public:
  FirefoxTabArticle(const FirefoxTabArticle&) = delete;
  FirefoxTabArticle& operator=(const FirefoxTabArticle&) = delete;
  ~FirefoxTabArticle() override;

  // Keeps `article`, the one of the page at `url`, in place of the tab's last.
  static void Set(content::WebContents& tab,
                  const GURL& url,
                  std::unique_ptr<DistilledArticleProto> article);

  // The tab's article if it is the one of `url`, or null.
  static const DistilledArticleProto* Get(content::WebContents& tab,
                                          const GURL& url);

 private:
  friend class content::WebContentsUserData<FirefoxTabArticle>;

  FirefoxTabArticle(content::WebContents* tab,
                    const GURL& url,
                    std::unique_ptr<DistilledArticleProto> article);

  const GURL url_;
  const std::unique_ptr<DistilledArticleProto> article_;

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

// What the viewer shows for `url`, an http: or https: page, when the tab no
// longer has its article, as after a restart: it goes to the page, which the
// tab then loads as its own.
std::string GetFirefoxOriginalPageHtml(const GURL& url);

}  // namespace web_distiller

#endif  // COMPONENTS_WEB_DISTILLER_CONTENT_BROWSER_FIREFOX_TAB_ARTICLE_H_
