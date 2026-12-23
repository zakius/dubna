// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/tabs/firefox_reader_mode.h"

#include <algorithm>
#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/strings/escape.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"
#include "chrome/browser/reader_mode/tab_utils.h"
#include "chrome/common/extensions/api/tabs.h"
#include "components/web_distiller/content/browser/distiller_page_web_contents.h"
#include "components/web_distiller/content/browser/firefox_tab_article.h"
#include "components/web_distiller/core/distiller.h"
#include "components/web_distiller/core/distiller_options.h"
#include "components/web_distiller/core/proto/distilled_article.pb.h"
#include "components/web_distiller/core/url_constants.h"
#include "components/web_distiller/core/url_utils.h"
#include "components/web_distiller/core/web_distiller_features.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/page.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "mojo/public/cpp/bindings/callback_helpers.h"
#include "ui/base/page_transition_types.h"
#include "ui/gfx/geometry/size.h"
#include "url/gurl.h"

namespace extensions {

namespace {

// How long a page may go on loading after DOMContentLoaded before it is
// checked: a slow ad or image doesn't change whether the page is an article.
constexpr base::TimeDelta kLoadLimit = base::Milliseconds(500);

bool HasFirefoxAddOn(content::BrowserContext* context) {
  return std::ranges::any_of(
      ExtensionRegistry::Get(context)->enabled_extensions(),
      [](const auto& extension) { return IsFirefoxAddOn(*extension); });
}

// Whether the distiller takes the tab's page: an http: or https: page. Never on
// the desktop: only --enable-dom-distiller, which Android sets, gives a profile
// the viewer that shows the article (reader_mode::RegisterViewerSource()).
// Whether every desktop profile gets it is an open question of zakius/dubna#78.
bool CanBeArticle(content::WebContents& contents) {
  return web_distiller::IsWebDistillerEnabled() &&
         web_distiller::url_utils::IsUrlDistillable(
             contents.GetLastCommittedURL()) &&
         !contents.GetPrimaryMainFrame()->IsErrorDocument();
}

}  // namespace

FirefoxReaderMode::FirefoxReaderMode(content::WebContents* web_contents)
    : content::WebContentsObserver(web_contents),
      content::WebContentsUserData<FirefoxReaderMode>(*web_contents) {}

FirefoxReaderMode::~FirefoxReaderMode() = default;

base::CallbackListSubscription FirefoxReaderMode::RegisterIsArticle(
    base::RepeatingClosure callback) {
  return callbacks_.Add(std::move(callback));
}

void FirefoxReaderMode::PrimaryPageChanged(content::Page& page) {
  timer_.Stop();
  // The check of the page that the tab leaves.
  weak_factory_.InvalidateWeakPtrs();
  if (is_article_) {
    SetIsArticle(false);
  }
  // A page from the back-forward cache, or a prerendered one, may have loaded
  // already.
  if (page.GetMainDocument().IsDOMContentLoaded()) {
    CheckPage();
  }
}

void FirefoxReaderMode::DOMContentLoaded(content::RenderFrameHost* frame) {
  if (frame->IsInPrimaryMainFrame()) {
    timer_.Start(FROM_HERE, kLoadLimit, this, &FirefoxReaderMode::CheckPage);
  }
}

void FirefoxReaderMode::DocumentOnLoadCompletedInPrimaryMainFrame() {
  if (timer_.IsRunning()) {
    timer_.FireNow();
  }
}

void FirefoxReaderMode::CheckPage() {
  if (CanBeArticle(*web_contents()) &&
      HasFirefoxAddOn(web_contents()->GetBrowserContext())) {
    RunHeuristicsOnWebContents(web_contents(),
                               base::BindOnce(&FirefoxReaderMode::SetIsArticle,
                                              weak_factory_.GetWeakPtr()));
  }
}

void FirefoxReaderMode::SetIsArticle(bool is_article) {
  is_article_ = is_article;
  callbacks_.Notify();
}

void FirefoxReaderMode::ShowArticle(base::OnceCallback<void(bool)> callback) {
  // Without the distiller's service, whose articles all windows share
  // (firefox_tab_article.h).
  distiller_ =
      web_distiller::DistillerFactoryImpl(web_distiller::DistillerOptions())
          .CreateDistiller();
  const GURL& url = web_contents()->GetLastCommittedURL();
  // If the tab closes or leaves the page first, `callback` gets false.
  distiller_->DistillPage(
      url,
      std::make_unique<web_distiller::DistillerPageWebContents>(
          web_contents()->GetBrowserContext(), gfx::Size(),
          std::make_unique<web_distiller::SourcePageHandleWebContents>(
              web_contents(), /*owned=*/false)),
      base::BindOnce(&FirefoxReaderMode::OnDistilled,
                     weak_factory_.GetWeakPtr(), url,
                     mojo::WrapCallbackWithDefaultInvokeIfNotRun(
                         std::move(callback), false)));
}

void FirefoxReaderMode::OnDistilled(
    const GURL& url,
    base::OnceCallback<void(bool)> callback,
    std::unique_ptr<web_distiller::DistilledArticleProto> article,
    web_distiller::DistillationParseResult result) {
  // It is the caller.
  base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(
      FROM_HERE, std::move(distiller_));
  const bool has_article =
      result == web_distiller::DistillationParseResult::kSuccess &&
      article->pages_size() > 0 && !article->pages(0).html().empty();
  if (has_article) {
    web_distiller::FirefoxTabArticle::Set(*web_contents(), url,
                                          std::move(article));
    content::NavigationController::LoadURLParams params(
        web_distiller::url_utils::GetDistillerViewUrlFromUrl(
            web_distiller::kWebDistillerScheme, url,
            base::UTF16ToUTF8(web_contents()->GetTitle())));
    params.transition_type = ui::PAGE_TRANSITION_AUTO_BOOKMARK;
    web_contents()->GetController().LoadURLWithParams(params);
  }
  std::move(callback).Run(has_article);
}

WEB_CONTENTS_USER_DATA_KEY_IMPL(FirefoxReaderMode);

void SetFirefoxReaderMode(content::WebContents& contents,
                          const Extension* extension,
                          api::tabs::Tab& tab) {
  if (extension && !IsFirefoxAddOn(*extension)) {
    return;
  }
  const FirefoxReaderMode* reader_mode =
      FirefoxReaderMode::FromWebContents(&contents);
  tab.is_article = reader_mode && reader_mode->is_article();
  const GURL& url = contents.GetLastCommittedURL();
  tab.is_in_reader_mode = web_distiller::url_utils::IsDistilledPage(url);
  if (extension && *tab.is_in_reader_mode) {
    tab.url = base::StrCat(
        {"about:reader?url=",
         base::EscapeQueryParamValue(
             web_distiller::url_utils::GetOriginalUrlFromDistillerUrl(url)
                 .spec(),
             /*use_plus=*/false)});
  }
}

void ToggleFirefoxReaderMode(content::WebContents& contents,
                             base::OnceCallback<void(bool)> callback) {
  const GURL& url = contents.GetLastCommittedURL();
  if (web_distiller::url_utils::IsDistilledPage(url)) {
    const GURL original =
        web_distiller::url_utils::GetOriginalUrlFromDistillerUrl(url);
    content::NavigationController& controller = contents.GetController();
    // As in Firefox, back to the page if it is the entry before.
    content::NavigationEntry* previous = controller.GetEntryAtOffset(-1);
    if (previous && previous->GetURL() == original) {
      controller.GoToOffset(-1);
    } else {
      controller.LoadURLWithParams(
          content::NavigationController::LoadURLParams(original));
    }
    std::move(callback).Run(true);
    return;
  }
  if (!CanBeArticle(contents)) {
    std::move(callback).Run(false);
    return;
  }
  // Checked anew: the page may have loaded before the first Firefox add-on was
  // enabled, or have changed since.
  RunHeuristicsOnWebContents(
      &contents,
      base::BindOnce(
          [](base::WeakPtr<content::WebContents> contents,
             base::OnceCallback<void(bool)> callback, bool is_article) {
            FirefoxReaderMode* reader_mode =
                contents ? FirefoxReaderMode::FromWebContents(contents.get())
                         : nullptr;
            if (reader_mode && is_article) {
              reader_mode->ShowArticle(std::move(callback));
            } else {
              std::move(callback).Run(false);
            }
          },
          contents.GetWeakPtr(), std::move(callback)));
}

}  // namespace extensions
