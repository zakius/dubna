// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/tabs/firefox_tabs_api.h"

#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "chrome/browser/extensions/api/tabs/firefox_tab_capture.h"
#include "chrome/browser/extensions/api/tabs/tabs_constants.h"
#include "chrome/browser/extensions/api/tabs/tabs_util.h"
#include "chrome/browser/extensions/chrome_extension_function_details.h"
#include "chrome/browser/extensions/extension_tab_util.h"
#include "chrome/browser/extensions/window_controller.h"
#include "chrome/common/extensions/api/tabs.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"

#if !BUILDFLAG(IS_ANDROID)
#include "chrome/browser/extensions/api/tabs/firefox_reader_mode.h"
#endif

namespace extensions {

namespace tabs = api::tabs;

namespace {

// The tab `tab_id` or, without one, the active tab of the current window. Null
// with an `error` if there is none.
content::WebContents* GetTab(ExtensionFunction& function,
                             std::optional<int> tab_id,
                             std::string* error) {
  content::WebContents* contents = nullptr;
  if (tab_id) {
    tabs_util::GetTabById(*tab_id, function.browser_context(),
                          function.include_incognito_information(),
                          /*window_out=*/nullptr, &contents,
                          /*index_out=*/nullptr, error);
    return contents;
  }
  WindowController* window =
      ChromeExtensionFunctionDetails(&function).GetCurrentWindowController();
  if (!window) {
    *error = ExtensionTabUtil::kNoCurrentWindowError;
    return nullptr;
  }
  contents = window->GetActiveTab();
  if (!contents) {
    *error = tabs_constants::kNoSelectedTabError;
  }
  return contents;
}

}  // namespace

TabsCaptureTabFunction::TabsCaptureTabFunction() = default;

TabsCaptureTabFunction::~TabsCaptureTabFunction() = default;

ExtensionFunction::ResponseAction TabsCaptureTabFunction::Run() {
  std::optional<tabs::CaptureTab::Params> params =
      tabs::CaptureTab::Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);
  std::string error;
  content::WebContents* contents = GetTab(*this, params->tab_id, &error);
  if (!contents) {
    return RespondNow(Error(std::move(error)));
  }
  details_ = std::move(params->options);

  // tabs.create() answers before the tab has a page.
  if (!contents->GetPrimaryMainFrame()->GetEmbeddingToken() &&
      contents->IsLoading()) {
    AddRef();  // Balanced in EndWait().
    Observe(contents);
    return RespondLater();
  }
  Capture(*contents);
  return did_respond() ? AlreadyResponded() : RespondLater();
}

void TabsCaptureTabFunction::DidFinishNavigation(
    content::NavigationHandle* navigation) {
  if (navigation->IsInPrimaryMainFrame() && navigation->HasCommitted()) {
    DidStopLoading();
  }
}

void TabsCaptureTabFunction::DidStopLoading() {
  content::WebContents& contents = *web_contents();
  Observe(nullptr);
  Capture(contents);
  EndWait();
}

void TabsCaptureTabFunction::WebContentsDestroyed() {
  Respond(Error(kFirefoxInvisibleTabError));
  EndWait();
}

void TabsCaptureTabFunction::Capture(content::WebContents& contents) {
  std::string error;
  if (!CanFirefoxAddOnCapture(*extension(), contents,
                              /*active_tab_suffices=*/false, &error)) {
    Respond(Error(std::move(error)));
    return;
  }
  CaptureFirefoxTab(
      contents, details_,
      base::BindOnce(
          [](scoped_refptr<TabsCaptureTabFunction> function,
             FirefoxTabCapture capture) {
            function->Respond(
                capture.has_value()
                    ? function->WithArguments(std::move(*capture))
                    : function->Error(std::move(capture.error())));
          },
          base::WrapRefCounted(this)));
}

void TabsCaptureTabFunction::EndWait() {
  Release();  // Balanced in Run().
}

ExtensionFunction::ResponseAction TabsWarmupFunction::Run() {
  std::optional<tabs::Warmup::Params> params =
      tabs::Warmup::Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);
  std::string error;
  if (!GetTab(*this, params->tab_id, &error)) {
    return RespondNow(Error(std::move(error)));
  }
  return RespondNow(NoArguments());
}

#if !BUILDFLAG(IS_ANDROID)
ExtensionFunction::ResponseAction TabsToggleReaderModeFunction::Run() {
  std::optional<tabs::ToggleReaderMode::Params> params =
      tabs::ToggleReaderMode::Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);
  std::string error;
  content::WebContents* contents = GetTab(*this, params->tab_id, &error);
  if (!contents) {
    return RespondNow(Error(std::move(error)));
  }
  ToggleFirefoxReaderMode(
      *contents, base::BindOnce(&TabsToggleReaderModeFunction::OnToggled,
                                base::WrapRefCounted(this)));
  return did_respond() ? AlreadyResponded() : RespondLater();
}

void TabsToggleReaderModeFunction::OnToggled(bool toggled) {
  Respond(toggled ? NoArguments()
                  : Error("The specified tab cannot be placed into reader "
                          "mode."));
}
#endif  // !BUILDFLAG(IS_ANDROID)

}  // namespace extensions
