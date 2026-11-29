// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/firefox_browser_style.h"

#include <string>

#include "base/values.h"
#include "content/public/renderer/render_frame.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/manifest.h"
#include "extensions/common/mojom/view_type.mojom.h"
#include "extensions/grit/extensions_renderer_generated_resources.h"
#include "extensions/renderer/extension_frame_helper.h"
#include "third_party/blink/public/platform/web_string.h"
#include "third_party/blink/public/web/web_document.h"
#include "third_party/blink/public/web/web_firefox_browser_style.h"
#include "third_party/blink/public/web/web_local_frame.h"
#include "ui/base/resource/resource_bundle.h"
#include "url/gurl.h"

namespace extensions {

namespace {

// The view type of `frame`, if it is a top document.
mojom::ViewType TopViewType(blink::WebLocalFrame* frame) {
  if (frame->Parent()) {
    return mojom::ViewType::kInvalid;
  }
  content::RenderFrame* render_frame =
      content::RenderFrame::FromWebFrame(frame);
  ExtensionFrameHelper* helper =
      render_frame ? ExtensionFrameHelper::Get(render_frame) : nullptr;
  return helper ? helper->view_type() : mojom::ViewType::kInvalid;
}

// Firefox's browser_style defaults to false in browser_action and
// page_action.
bool PopupHasBrowserStyle(const Extension& extension,
                          const GURL& document_url) {
  const base::DictValue* manifest = extension.manifest()->value();
  const base::DictValue* action = manifest->FindDict("browser_action");
  const base::DictValue* page_action = manifest->FindDict("page_action");
  if (page_action) {
    const std::string* popup = page_action->FindString("default_popup");
    if (!action ||
        (popup && extension.ResolveExtensionURL(*popup) == document_url)) {
      action = page_action;
    }
  }
  return action && action->FindBool("browser_style").value_or(false);
}

// Firefox's browser_style defaults to true in sidebar_action.
bool SidebarHasBrowserStyle(const Extension& extension) {
  const base::DictValue* sidebar =
      extension.manifest()->value()->FindDict("sidebar_action");
  return sidebar && sidebar->FindBool("browser_style").value_or(true);
}

// Firefox's browser_style defaults to true in options_ui, and Firefox
// gives it only to the options page inline in its add-ons page: not when it
// opens in a tab, nor to the page loaded in a tab or a frame.
bool OptionsHasBrowserStyle(const Extension& extension,
                            const GURL& document_url) {
  const base::DictValue* options =
      extension.manifest()->value()->FindDict("options_ui");
  if (!options || options->FindBool("open_in_tab").value_or(false)) {
    return false;
  }
  const std::string* page = options->FindString("page");
  return page && extension.ResolveExtensionURL(*page) == document_url &&
         options->FindBool("browser_style").value_or(true);
}

bool HasBrowserStyle(blink::WebLocalFrame* frame,
                     const Extension& extension,
                     const GURL& document_url) {
  switch (TopViewType(frame)) {
    case mojom::ViewType::kExtensionPopup:
      return PopupHasBrowserStyle(extension, document_url);
    case mojom::ViewType::kExtensionSidePanel:
      return SidebarHasBrowserStyle(extension);
    case mojom::ViewType::kExtensionGuest:
      return OptionsHasBrowserStyle(extension, document_url);
    default:
      return false;
  }
}

}  // namespace

void InsertFirefoxBrowserStyle(blink::WebLocalFrame* frame,
                               const Extension* extension,
                               const GURL& document_url) {
  if (!extension || !IsFirefoxAddOn(*extension) ||
      extension->manifest_version() >= 3 ||
      !HasBrowserStyle(frame, *extension, document_url)) {
    return;
  }
  std::string sheet =
      ui::ResourceBundle::GetSharedInstance().LoadDataResourceString(
          IDR_EXTENSIONS_RENDERER_GENERATED_FIREFOX_EXTENSION_CSS);
  blink::WebStyleSheetKey key =
      blink::WebString::FromAscii(blink::kWebFirefoxBrowserStyleSheetKey);
  frame->GetDocument().InsertStyleSheet(blink::WebString::FromUtf8(sheet),
                                        &key);
}

}  // namespace extensions
