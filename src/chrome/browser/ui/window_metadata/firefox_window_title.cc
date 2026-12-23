// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/ui/window_metadata/firefox_window_title.h"

#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "content/public/browser/web_contents.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/common/extension.h"
#include "extensions/common/extension_set.h"
#include "extensions/common/firefox_add_on.h"

namespace {

// The name of the Firefox add-on whose page the popup `window` shows, with a
// separator, or empty.
std::u16string AddOnPrefix(const BrowserWindowInterface& window,
                           content::WebContents* contents) {
  if (!contents ||
      (window.GetType() != BrowserWindowInterface::TYPE_POPUP &&
       window.GetType() != BrowserWindowInterface::TYPE_APP_POPUP)) {
    return std::u16string();
  }
  const extensions::Extension* extension =
      extensions::ExtensionRegistry::Get(contents->GetBrowserContext())
          ->enabled_extensions()
          .GetExtensionOrAppByURL(contents->GetLastCommittedURL());
  if (!extension || !extensions::IsFirefoxAddOn(*extension)) {
    return std::u16string();
  }
  return base::StrCat({base::UTF8ToUTF16(extension->name()), u" - "});
}

}  // namespace

std::u16string FirefoxWindowTitle(const BrowserWindowInterface& window,
                                  content::WebContents* contents,
                                  const std::u16string& preface,
                                  const std::u16string& title) {
  return base::StrCat({preface, AddOnPrefix(window, contents), title});
}
