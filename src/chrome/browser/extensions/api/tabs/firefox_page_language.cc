// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/tabs/firefox_page_language.h"

#include <utility>

#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/browser/translate/chrome_translate_client.h"
#include "chrome/browser/translate/translate_service.h"
#include "components/translate/content/browser/content_translate_driver.h"
#include "components/translate/core/browser/language_state.h"
#include "components/translate/core/browser/translate_driver.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/common/page_type.h"
#include "url/gurl.h"

namespace extensions {

namespace {

constexpr char kUnknownLanguage[] = "und";

// Waits for the tab's page, asks it, runs `callback` and deletes itself.
class PageLanguageRequest
    : public content::WebContentsObserver,
      public translate::TranslateDriver::LanguageDetectionObserver {
 public:
  PageLanguageRequest(
      content::WebContents& contents,
      base::OnceCallback<void(std::optional<std::string>)> callback)
      : content::WebContentsObserver(&contents),
        callback_(std::move(callback)) {
    driver_observation_.Observe(client().GetTranslateDriver());
  }

  void Start() {
    content::NavigationEntry& entry =
        *web_contents()->GetController().GetLastCommittedEntry();
    if (entry.IsInitialEntry() &&
        web_contents()->HasUncommittedNavigationInPrimaryMainFrame()) {
      return;
    }
    const GURL& url = web_contents()->GetLastCommittedURL();
    // Chromium doesn't look for the language of an error page or of a page's
    // source, so the translate driver would never hear of them.
    if (url.is_empty() || url.IsAboutBlank() || entry.IsViewSourceMode() ||
        entry.GetPageType() == content::PAGE_TYPE_ERROR) {
      Finish(kUnknownLanguage);
      return;
    }
    if (!TranslateService::IsTranslatableURL(url)) {
      Finish(std::nullopt);
      return;
    }
    // Without a language, the page isn't parsed yet: OnLanguageDetermined().
    if (!client().GetLanguageState().source_language().empty()) {
      AskPage();
    }
  }

 private:
  ~PageLanguageRequest() override = default;

  ChromeTranslateClient& client() {
    return *ChromeTranslateClient::FromWebContents(web_contents());
  }

  void AskPage() {
    client().translate_driver()->DetectFirefoxLanguage(base::BindOnce(
        &PageLanguageRequest::OnPageAnswered, weak_factory_.GetWeakPtr()));
  }

  void OnPageAnswered(const std::string& language) {
    // Empty if the page went away. The next page will answer.
    if (!language.empty()) {
      Finish(language);
    }
  }

  void Finish(std::optional<std::string> language) {
    std::move(callback_).Run(std::move(language));
    delete this;
  }

  // content::WebContentsObserver:
  void DidFinishNavigation(
      content::NavigationHandle* navigation_handle) override {
    if (navigation_handle->IsInPrimaryMainFrame()) {
      // The navigation still counts as uncommitted while its end is announced.
      base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
          FROM_HERE, base::BindOnce(&PageLanguageRequest::Start,
                                    weak_factory_.GetWeakPtr()));
    }
  }
  void PrimaryMainFrameRenderProcessGone(
      base::TerminationStatus status) override {
    Finish(kUnknownLanguage);
  }
  void WebContentsDestroyed() override {
    driver_observation_.Reset();
    Finish(kUnknownLanguage);
  }

  // translate::TranslateDriver::LanguageDetectionObserver:
  void OnLanguageDetermined(
      const translate::LanguageDetectionDetails& details) override {
    AskPage();
  }

  base::OnceCallback<void(std::optional<std::string>)> callback_;
  base::ScopedObservation<translate::TranslateDriver,
                          translate::TranslateDriver::LanguageDetectionObserver>
      driver_observation_{this};
  base::WeakPtrFactory<PageLanguageRequest> weak_factory_{this};
};

}  // namespace

void DetectFirefoxPageLanguage(
    content::WebContents& contents,
    base::OnceCallback<void(std::optional<std::string>)> callback) {
  (new PageLanguageRequest(contents, std::move(callback)))->Start();
}

}  // namespace extensions
