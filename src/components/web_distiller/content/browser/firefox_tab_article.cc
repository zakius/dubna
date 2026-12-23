// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "components/web_distiller/content/browser/firefox_tab_article.h"

#include <utility>

#include "base/memory/ptr_util.h"
#include "base/strings/escape.h"
#include "base/strings/strcat.h"
#include "components/web_distiller/core/proto/distilled_article.pb.h"
#include "content/public/browser/web_contents.h"

namespace web_distiller {

FirefoxTabArticle::FirefoxTabArticle(
    content::WebContents* tab,
    const GURL& url,
    std::unique_ptr<DistilledArticleProto> article)
    : content::WebContentsUserData<FirefoxTabArticle>(*tab),
      url_(url),
      article_(std::move(article)) {}

FirefoxTabArticle::~FirefoxTabArticle() = default;

// static
void FirefoxTabArticle::Set(content::WebContents& tab,
                            const GURL& url,
                            std::unique_ptr<DistilledArticleProto> article) {
  // CreateForWebContents() would keep the tab's last article.
  tab.SetUserData(UserDataKey(), base::WrapUnique(new FirefoxTabArticle(
                                     &tab, url, std::move(article))));
}

// static
const DistilledArticleProto* FirefoxTabArticle::Get(content::WebContents& tab,
                                                    const GURL& url) {
  const FirefoxTabArticle* kept = FromWebContents(&tab);
  return kept && kept->url_ == url ? kept->article_.get() : nullptr;
}

std::string GetFirefoxOriginalPageHtml(const GURL& url) {
  return base::StrCat(
      {"<!doctype html><meta http-equiv=\"refresh\" content=\"0; url=",
       base::EscapeForHTML(url.spec()), "\">"});
}

WEB_CONTENTS_USER_DATA_KEY_IMPL(FirefoxTabArticle);

}  // namespace web_distiller
