// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/tabs/firefox_tab_print.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include <variant>

#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/location.h"
#include "base/memory/ref_counted_memory.h"
#include "base/memory/weak_ptr.h"
#include "base/strings/escape.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/thread_pool.h"
#include "chrome/browser/download/download_prefs.h"
#include "chrome/browser/extensions/chrome_extension_function_details.h"
#include "chrome/browser/extensions/extension_tab_util.h"
#include "chrome/browser/extensions/window_controller.h"
#include "chrome/browser/printing/print_view_manager.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/select_file_policy/chrome_select_file_policy.h"
#include "chrome/browser/ui/webui/print_preview/pdf_printer_handler.h"
#include "chrome/common/extensions/api/tabs.h"
#include "components/printing/browser/print_to_pdf/pdf_print_result.h"
#include "components/printing/browser/print_to_pdf/pdf_print_utils.h"
#include "components/printing/common/print.mojom.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/web_contents.h"
#include "ui/shell_dialogs/selected_file_info.h"
#include "url/gurl.h"

namespace extensions {

namespace tabs = api::tabs;

namespace {

// The current window, if its active tab can be printed. Null with an `error`
// if not: a policy may forbid it, or a dialog may be open in the tab.
BrowserWindowInterface* GetWindowToPrint(ExtensionFunction& function,
                                         std::string* error) {
  WindowController* window =
      ChromeExtensionFunctionDetails(&function).GetCurrentWindowController();
  BrowserWindowInterface* browser =
      window ? window->GetBrowserWindowInterface() : nullptr;
  if (!browser) {
    *error = ExtensionTabUtil::kNoCurrentWindowError;
    return nullptr;
  }
  if (!chrome::CanPrint(browser)) {
    *error = "The active tab can't be printed now";
    return nullptr;
  }
  return browser;
}

// One of Firefox's header and footer texts as HTML. The print code fills in
// the elements of these classes, as in its own headers.
std::string TextToHtml(const std::string& text) {
  // As Firefox replaces them: "&PT" before "&P".
  static constexpr std::pair<std::string_view, std::string_view> kCodes[] = {
      {"&D", "<bdi class=date></bdi>"},
      {"&PT", "<bdi class=pageNumber></bdi> of <bdi class=totalPages></bdi>"},
      {"&P", "<bdi class=pageNumber></bdi>"},
      {"&T", "<bdi class=title></bdi>"},
      {"&U", "<bdi class=url></bdi>"},
      {"&L", "<bdi class=totalPages></bdi>"},
  };
  std::string html = base::EscapeForHTML(text);
  for (const auto& [code, element] : kCodes) {
    base::ReplaceSubstringsAfterOffset(&html, 0, base::EscapeForHTML(code),
                                       element);
  }
  return html;
}

// The header or footer: its texts at `edge` ("top" or "bottom") of the paper,
// `distance` inches from it. It is cut off where the page's margin ends, and
// each text where the next one starts.
std::string HeaderToHtml(std::string_view edge,
                         double distance,
                         const tabs::PageSettings& settings,
                         const std::string& left,
                         const std::string& center,
                         const std::string& right) {
  auto cell = [](std::string_view align, const std::string& text) {
    return base::StrCat(
        {"<div style=\"flex:1 1 0;min-width:0;overflow:hidden;"
         "text-overflow:ellipsis;text-align:",
         align, "\">", TextToHtml(text), "</div>"});
  };
  return base::StrCat(
      {"<style>#header,#footer{position:relative;overflow:hidden;padding:0}"
       "</style><div style=\"position:absolute;display:flex;gap:6pt;"
       "font-size:8pt;white-space:nowrap;",
       edge, ":", base::NumberToString(distance),
       "in;left:", base::NumberToString(settings.edge_left.value_or(0)),
       "in;right:", base::NumberToString(settings.edge_right.value_or(0)),
       "in\">", cell("left", left),
       center.empty() ? std::string() : cell("center", center),
       cell("right", right), "</div>"});
}

// `settings` with Firefox's defaults, or an error.
std::variant<printing::mojom::PrintPagesParamsPtr, std::string> GetPrintParams(
    const GURL& url,
    const tabs::PageSettings& settings) {
  constexpr double kMillimetersPerInch = 25.4;
  const double unit =
      settings.paper_size_unit.value_or(0) == 1 ? 1 / kMillimetersPerInch : 1;
  const auto to_inches = [unit](std::optional<double> size) {
    return size ? std::make_optional(*size * unit) : std::nullopt;
  };
  const bool colors = settings.show_background_colors.value_or(false);
  const bool images = settings.show_background_images.value_or(false);
  constexpr double kDefaultMargin = 0.5;
  std::variant<printing::mojom::PrintPagesParamsPtr, std::string> result =
      print_to_pdf::GetPrintPagesParams(
          url, /*landscape=*/settings.orientation.value_or(0) == 1,
          /*display_header_footer=*/true,
          /*print_background=*/colors || images,
          /*scale=*/std::nullopt, to_inches(settings.paper_width),
          to_inches(settings.paper_height),
          settings.margin_top.value_or(kDefaultMargin),
          settings.margin_bottom.value_or(kDefaultMargin),
          settings.margin_left.value_or(kDefaultMargin),
          settings.margin_right.value_or(kDefaultMargin),
          HeaderToHtml("top", settings.edge_top.value_or(0), settings,
                       settings.header_left.value_or("&T"),
                       settings.header_center.value_or(""),
                       settings.header_right.value_or("&U")),
          HeaderToHtml("bottom", settings.edge_bottom.value_or(0), settings,
                       settings.footer_left.value_or("&PT"),
                       settings.footer_center.value_or(""),
                       settings.footer_right.value_or("&D")),
          /*prefer_css_page_size=*/false, /*generate_tagged_pdf=*/std::nullopt,
          /*generate_document_outline=*/std::nullopt);
  if (std::holds_alternative<std::string>(result)) {
    return result;
  }
  printing::mojom::PrintParams& params =
      *std::get<printing::mojom::PrintPagesParamsPtr>(result)->params;
  params.print_background_colors = colors;
  params.print_background_images = images;
  // As in Firefox, a page that is shrunk to fit the paper, down to 20%, isn't
  // scaled too.
  const bool shrink_to_fit = settings.shrink_to_fit.value_or(true);
  params.maximum_shrink_factor = shrink_to_fit ? 5 : 1;
  if (!shrink_to_fit) {
    // Firefox has no limits. These keep the page's layout and the number of
    // its pages within reason.
    params.scale_factor = std::clamp(settings.scaling.value_or(1), 0.01, 10.0);
  }
  return result;
}

// The name that the dialog proposes: `name`, else the page's title, else from
// its URL.
base::FilePath GetFileName(content::WebContents& contents,
                           const std::optional<std::string>& name) {
  if (name && !name->empty()) {
    return printing::PdfPrinterHandler::GetFileNameForPrintJobTitle(
        base::UTF8ToUTF16(*name));
  }
  // The entry's own title: WebContents::GetTitle() is the URL without one.
  const GURL& url = contents.GetLastCommittedURL();
  return printing::PdfPrinterHandler::GetFileName(
      url, contents.GetController().GetLastCommittedEntry()->GetTitle(),
      /*is_savable=*/url.is_valid());
}

// Writes `pdf`, null if the page couldn't be printed, to `path`. How that went,
// in Firefox's words.
std::string SavePdf(const base::FilePath& path,
                    scoped_refptr<base::RefCountedMemory> pdf) {
  const bool replaces = base::PathExists(path) && !base::DirectoryExists(path);
  if (pdf && base::WriteFile(path, *pdf)) {
    return replaces ? "replaced" : "saved";
  }
  return replaces ? "not_replaced" : "not_saved";
}

// Prints the page in `contents` to `path`, and gives `done` SavePdf()'s word.
void PrintToFile(base::WeakPtr<content::WebContents> contents,
                 printing::mojom::PrintPagesParamsPtr print_params,
                 const base::FilePath& path,
                 base::OnceCallback<void(const std::string&)> done) {
  auto save = base::BindOnce(
      [](const base::FilePath& path,
         base::OnceCallback<void(const std::string&)> done,
         print_to_pdf::PdfPrintResult result,
         scoped_refptr<base::RefCountedMemory> pdf) {
        base::ThreadPool::PostTaskAndReplyWithResult(
            FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
            base::BindOnce(&SavePdf, path, std::move(pdf)), std::move(done));
      },
      path, std::move(done));
  // The user may have closed the tab while the dialog was open.
  if (!contents) {
    std::move(save).Run(print_to_pdf::PdfPrintResult::kPrintFailure, nullptr);
    return;
  }
  DownloadPrefs::FromBrowserContext(contents->GetBrowserContext())
      ->SetSaveFilePath(path.DirName());
  printing::PrintViewManager::FromWebContents(contents.get())
      ->PrintToPdf(contents->GetPrimaryMainFrame(), /*page_ranges=*/"",
                   std::move(print_params), std::move(save));
}

}  // namespace

ExtensionFunction::ResponseAction TabsPrintFunction::Run() {
  std::string error;
  BrowserWindowInterface* browser = GetWindowToPrint(*this, &error);
  if (!browser) {
    return RespondNow(Error(std::move(error)));
  }
  chrome::Print(browser);
  return RespondNow(NoArguments());
}

TabsSaveAsPDFFunction::TabsSaveAsPDFFunction() = default;

TabsSaveAsPDFFunction::~TabsSaveAsPDFFunction() {
  if (dialog_) {
    dialog_->ListenerDestroyed();
  }
}

ExtensionFunction::ResponseAction TabsSaveAsPDFFunction::Run() {
  std::optional<tabs::SaveAsPDF::Params> params =
      tabs::SaveAsPDF::Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);
  std::string error;
  BrowserWindowInterface* browser = GetWindowToPrint(*this, &error);
  if (!browser) {
    return RespondNow(Error(std::move(error)));
  }
  content::WebContents& contents = *ChromeExtensionFunctionDetails(this)
                                        .GetCurrentWindowController()
                                        ->GetActiveTab();
  std::variant<printing::mojom::PrintPagesParamsPtr, std::string> print_params =
      GetPrintParams(contents.GetLastCommittedURL(), params->page_settings);
  if (std::holds_alternative<std::string>(print_params)) {
    return RespondNow(Error(std::get<std::string>(print_params)));
  }
  print_to_file_ = base::BindOnce(
      &PrintToFile, contents.GetWeakPtr(),
      std::move(std::get<printing::mojom::PrintPagesParamsPtr>(print_params)));

  const base::FilePath::StringType extension = FILE_PATH_LITERAL("pdf");
  ui::SelectFileDialog::FileTypeInfo file_types;
  file_types.extensions = {{extension}};
  file_types.include_all_files = true;
  file_types.allowed_paths = ui::SelectFileDialog::FileTypeInfo::NATIVE_PATH;
  AddRef();  // Balanced in Finish().
  dialog_ = ui::SelectFileDialog::Create(
      this, std::make_unique<ChromeSelectFilePolicy>(&contents));
  dialog_->SelectFile(
      ui::SelectFileDialog::SELECT_SAVEAS_FILE, /*title=*/std::u16string(),
      DownloadPrefs::FromBrowserContext(contents.GetBrowserContext())
          ->SaveFilePath()
          .Append(GetFileName(contents, params->page_settings.to_file_name)),
      &file_types, /*file_type_index=*/1, extension,
      contents.GetTopLevelNativeWindow());
  return RespondLater();
}

void TabsSaveAsPDFFunction::FileSelected(const ui::SelectedFileInfo& file,
                                         int index) {
  std::move(print_to_file_)
      .Run(file.path(), base::BindOnce(&TabsSaveAsPDFFunction::Finish, this));
}

void TabsSaveAsPDFFunction::FileSelectionCanceled() {
  Finish("canceled");
}

void TabsSaveAsPDFFunction::Finish(const std::string& status) {
  Respond(WithArguments(status));
  Release();  // Balanced in Run().
}

}  // namespace extensions
