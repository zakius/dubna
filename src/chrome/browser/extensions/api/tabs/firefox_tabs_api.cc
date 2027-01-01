// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/tabs/firefox_tabs_api.h"

#include <optional>
#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "base/memory/scoped_refptr.h"
#include "chrome/browser/extensions/api/tabs/firefox_tab_capture.h"
#include "chrome/browser/extensions/api/tabs/tabs_constants.h"
#include "chrome/browser/extensions/api/tabs/tabs_util.h"
#include "chrome/browser/extensions/chrome_extension_function_details.h"
#include "chrome/browser/extensions/extension_tab_util.h"
#include "chrome/browser/extensions/window_controller.h"
#include "chrome/common/extensions/api/tabs.h"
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

ExtensionFunction::ResponseAction TabsCaptureTabFunction::Run() {
  std::optional<tabs::CaptureTab::Params> params =
      tabs::CaptureTab::Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);
  std::string error;
  content::WebContents* contents = GetTab(*this, params->tab_id, &error);
  if (!contents ||
      !CanFirefoxAddOnCapture(*extension(), *contents,
                              /*active_tab_suffices=*/false, &error)) {
    return RespondNow(Error(std::move(error)));
  }
  CaptureFirefoxTab(
      *extension(), *contents, std::move(params->options),
      base::BindOnce(
          [](scoped_refptr<TabsCaptureTabFunction> function,
             FirefoxTabCapture capture) {
            function->Respond(
                capture.has_value()
                    ? function->WithArguments(std::move(*capture))
                    : function->Error(std::move(capture.error())));
          },
          base::WrapRefCounted(this)));
  return did_respond() ? AlreadyResponded() : RespondLater();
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
