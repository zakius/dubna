// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_TAB_PRINT_H_
#define CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_TAB_PRINT_H_

#include <string>

#include "base/functional/callback.h"
#include "base/memory/scoped_refptr.h"
#include "extensions/browser/extension_function.h"
#include "ui/shell_dialogs/select_file_dialog.h"

namespace base {
class FilePath;
}  // namespace base

namespace ui {
struct SelectedFileInfo;
}  // namespace ui

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): Firefox's functions that
// print the active tab of the current window. Firefox for Android has none of
// them.

// tabs.print() and tabs.printPreview(), which are the same in Firefox: they
// open the browser's print dialog, and answer without waiting for the user.
class TabsPrintFunction : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("tabs.print", UNKNOWN)

 protected:
  ~TabsPrintFunction() override = default;

  // ExtensionFunction:
  ResponseAction Run() override;
};

class TabsPrintPreviewFunction : public TabsPrintFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("tabs.printPreview", UNKNOWN)

 protected:
  ~TabsPrintPreviewFunction() override = default;
};

// tabs.saveAsPDF(pageSettings): the user chooses a file, and the page is
// printed to it. The add-on learns only whether that worked.
class TabsSaveAsPDFFunction : public ExtensionFunction,
                              public ui::SelectFileDialog::Listener {
 public:
  DECLARE_EXTENSION_FUNCTION("tabs.saveAsPDF", UNKNOWN)

  TabsSaveAsPDFFunction();

 protected:
  ~TabsSaveAsPDFFunction() override;

  // ExtensionFunction:
  ResponseAction Run() override;

  // ui::SelectFileDialog::Listener:
  void FileSelected(const ui::SelectedFileInfo& file, int index) override;
  void FileSelectionCanceled() override;

 private:
  using StatusCallback = base::OnceCallback<void(const std::string& status)>;

  void Finish(const std::string& status);

  // Prints the tab to the file. A callback, since the generated registration of
  // the APIs' functions includes this header without depending on the print
  // code's generated headers.
  base::OnceCallback<void(const base::FilePath&, StatusCallback)>
      print_to_file_;
  scoped_refptr<ui::SelectFileDialog> dialog_;
};

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_TABS_FIREFOX_TAB_PRINT_H_
