// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/ui/extensions/firefox_search_prompt.h"

#include <utility>
#include <vector>

#include "base/functional/callback.h"
#include "base/strings/utf_string_conversions.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface_iterator.h"
#include "chrome/browser/ui/extensions/extension_dialog_utils.h"
#include "chrome/grit/generated_resources.h"
#include "chrome/grit/oganesson_strings.h"
#include "extensions/browser/ui_util.h"
#include "extensions/common/extension.h"
#include "ui/base/base_window.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/models/dialog_model.h"
#include "ui/base/mojom/dialog_button.mojom.h"

namespace extensions {

void ShowFirefoxSearchPrompt(Profile& profile,
                             const Extension& add_on,
                             const std::u16string& current_engine,
                             const std::u16string& new_engine,
                             base::OnceClosure agreed) {
  BrowserWindowInterface* window = nullptr;
  ForEachCurrentBrowserWindowInterfaceOrderedByActivation(
      [&](BrowserWindowInterface* browser) {
        if (browser->GetProfile() == &profile &&
            browser->GetType() == BrowserWindowInterface::TYPE_NORMAL) {
          window = browser;
        }
        return !window;
      });
  if (!window) {
    return;
  }
  // The add-on chooses both of its names, so a long one is cut.
  const std::vector<std::u16string> names = {
      ui_util::GetFixupExtensionNameForUIDisplay(
          base::UTF8ToUTF16(add_on.name())),
      ui_util::GetFixupExtensionNameForUIDisplay(current_engine),
      ui_util::GetFixupExtensionNameForUIDisplay(new_engine)};
  ShowModalDialog(
      window->GetWindow()->GetNativeWindow(),
      ui::DialogModel::Builder()
          .SetInternalName("FirefoxSearchPrompt")
          .SetTitle(l10n_util::GetStringUTF16(IDS_FIREFOX_SEARCH_PROMPT_TITLE))
          .AddParagraph(ui::DialogModelLabel(l10n_util::GetStringFUTF16(
              IDS_FIREFOX_SEARCH_PROMPT_TEXT, names, nullptr)))
          .AddOkButton(std::move(agreed),
                       ui::DialogModel::Button::Params().SetLabel(
                           l10n_util::GetStringUTF16(
                               IDS_CONFIRM_MESSAGEBOX_YES_BUTTON_LABEL)))
          .AddCancelButton(base::DoNothing(),
                           ui::DialogModel::Button::Params().SetLabel(
                               l10n_util::GetStringUTF16(
                                   IDS_CONFIRM_MESSAGEBOX_NO_BUTTON_LABEL)))
          // It opens by itself, maybe while the user types.
          .OverrideDefaultButton(ui::mojom::DialogButton::kNone)
          .OverrideShowCloseButton(false)
          .Build());
}

}  // namespace extensions
