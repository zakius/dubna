// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_TABS_API_H_
#define CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_TABS_API_H_

#include <optional>

#include "build/build_config.h"
#include "chrome/browser/extensions/api/tabs/tabs_api.h"
#include "content/public/browser/web_contents_observer.h"
#include "extensions/browser/extension_function.h"
#include "extensions/common/api/extension_types.h"

// tabs.print, printPreview and saveAsPDF.
#if !BUILDFLAG(IS_ANDROID)
#include "chrome/browser/extensions/api/tabs/firefox_tab_print.h"
#endif

namespace content {
class NavigationHandle;
class WebContents;
}  // namespace content

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): the functions of Firefox's
// tabs API that Chromium doesn't have.

// tabs.captureTab(tabId, options) (firefox_tab_capture.h).
class TabsCaptureTabFunction : public ExtensionFunction,
                               public content::WebContentsObserver {
 public:
  DECLARE_EXTENSION_FUNCTION("tabs.captureTab", UNKNOWN)

  TabsCaptureTabFunction();

 protected:
  ~TabsCaptureTabFunction() override;

  // ExtensionFunction:
  ResponseAction Run() override;

  // content::WebContentsObserver, while a new tab has no page yet:
  void DidFinishNavigation(content::NavigationHandle* navigation) override;
  void DidStopLoading() override;
  void WebContentsDestroyed() override;

 private:
  void Capture(content::WebContents& contents);
  void EndWait();

  std::optional<api::extension_types::ImageDetails> details_;
};

// tabs.warmup(tabId): in Firefox a hint that the user may select the tab soon,
// which draws it ahead. A tab here is drawn quickly enough when it's selected,
// so this only checks that there is such a tab.
class TabsWarmupFunction : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("tabs.warmup", UNKNOWN)

 protected:
  ~TabsWarmupFunction() override = default;

  // ExtensionFunction:
  ResponseAction Run() override;
};

#if !BUILDFLAG(IS_ANDROID)
// tabs.toggleReaderMode(tabId) (firefox_reader_mode.h).
class TabsToggleReaderModeFunction : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("tabs.toggleReaderMode", UNKNOWN)

 protected:
  ~TabsToggleReaderModeFunction() override = default;

  // ExtensionFunction:
  ResponseAction Run() override;

 private:
  void OnToggled(bool toggled);
};
#endif  // !BUILDFLAG(IS_ANDROID)

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_TABS_API_H_
