// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_READER_MODE_H_
#define CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_READER_MODE_H_

#include <memory>

#include "base/callback_list.h"
#include "base/functional/callback_forward.h"
#include "base/memory/weak_ptr.h"
#include "base/timer/timer.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/browser/web_contents_user_data.h"

namespace content {
class Page;
class RenderFrameHost;
class WebContents;
}  // namespace content

namespace web_distiller {
class DistilledArticleProto;
class Distiller;
enum class DistillationParseResult;
}  // namespace web_distiller

namespace extensions {

class Extension;

namespace api::tabs {
struct Tab;
}  // namespace api::tabs

// Firefox add-ons (dubna's webextensions/README.md): Firefox's reader mode is
// Chromium's DOM distiller here, since both show the article in the tab, in
// place of the page. Chromium's reading mode shows it in the side panel.

// Whether a tab's page is an article: what tabs.Tab.isArticle and
// tabs.onUpdated give. As in Firefox, the page is checked once, when it has
// loaded, with Mozilla's isProbablyReaderable(), which the distiller brings.
// Pages are checked only while a Firefox add-on is enabled.
class FirefoxReaderMode
    : public content::WebContentsObserver,
      public content::WebContentsUserData<FirefoxReaderMode> {
 public:
  FirefoxReaderMode(const FirefoxReaderMode&) = delete;
  FirefoxReaderMode& operator=(const FirefoxReaderMode&) = delete;
  ~FirefoxReaderMode() override;

  bool is_article() const { return is_article_; }

  // Runs `callback` when a page was checked, whatever the result, and when the
  // tab leaves an article.
  base::CallbackListSubscription RegisterIsArticle(
      base::RepeatingClosure callback);

  // Takes the page's article and shows it in the tab. `callback` gets whether
  // the page has one.
  void ShowArticle(base::OnceCallback<void(bool)> callback);

  // content::WebContentsObserver:
  void PrimaryPageChanged(content::Page& page) override;
  void DOMContentLoaded(content::RenderFrameHost* frame) override;
  void DocumentOnLoadCompletedInPrimaryMainFrame() override;

 private:
  friend class content::WebContentsUserData<FirefoxReaderMode>;

  explicit FirefoxReaderMode(content::WebContents* web_contents);

  void CheckPage();
  void SetIsArticle(bool is_article);
  void OnDistilled(
      const GURL& url,
      base::OnceCallback<void(bool)> callback,
      std::unique_ptr<web_distiller::DistilledArticleProto> article,
      web_distiller::DistillationParseResult result);

  bool is_article_ = false;
  // Runs from DOMContentLoaded until the page is checked.
  base::OneShotTimer timer_;
  base::RepeatingClosureList callbacks_;
  // Takes the article, from ShowArticle() to OnDistilled().
  std::unique_ptr<web_distiller::Distiller> distiller_;
  base::WeakPtrFactory<FirefoxReaderMode> weak_factory_{this};

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

// Sets `tab`'s isArticle and isInReaderMode, and the URL of a tab in reader
// mode to Firefox's, about:reader?url=, if `extension` is a Firefox add-on.
// Without an extension (a message's sender.tab), the receiver isn't known, and
// the renderer takes both properties from one that isn't a Firefox add-on.
void SetFirefoxReaderMode(content::WebContents& contents,
                          const Extension* extension,
                          api::tabs::Tab& tab);

// tabs.toggleReaderMode(): shows the article of the tab's page, or, in reader
// mode, the page again. `callback` gets false if the page has no article.
void ToggleFirefoxReaderMode(content::WebContents& contents,
                             base::OnceCallback<void(bool)> callback);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_READER_MODE_H_
