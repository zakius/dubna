// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

// Firefox add-ons (dubna's webextensions/README.md): when an add-on starts
// (install, enable, update, reload, the browser's start), Firefox runs its
// manifest's content scripts, CSS included, in the matching pages that are
// open already (ExtensionPolicyService::InjectContentScripts()). Chromium runs
// them only in pages that load later.
//
// A process gets an add-on's scripts once after each start of the add-on, and
// again when the add-on registers or removes some. So the manifest's scripts
// run in the process's documents when they first arrive, each up to the
// document's load point; the later points run them as in any page. That is
// once per document and start: a document that loads after the scripts arrived
// isn't open yet when they do. Each script goes through the checks of a page
// load (GetInjectionForScript() and ScriptInjection::TryToInject()).
//
// After an update or a reload they run again in the same documents, as in
// Firefox. Their isolated world is a new one: Dispatcher::UnloadExtension()
// forgets the old world and invalidates its extension APIs. The old style
// sheets have to go, or a page would keep them beside the new ones, and
// Firefox removes them when an add-on stops for any reason.

#include "extensions/renderer/firefox_open_pages.h"

#include <memory>
#include <utility>
#include <vector>

#include "content/public/renderer/render_frame.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/mojom/host_id.mojom.h"
#include "extensions/common/mojom/run_location.mojom-shared.h"
#include "extensions/common/user_script.h"
#include "extensions/renderer/extension_frame_helper.h"
#include "extensions/renderer/renderer_extension_registry.h"
#include "extensions/renderer/script_context.h"
#include "extensions/renderer/script_injection.h"
#include "extensions/renderer/script_injection_manager.h"
#include "extensions/renderer/user_script_set.h"
#include "extensions/renderer/user_script_set_manager.h"
#include "third_party/blink/public/common/tokens/tokens.h"
#include "third_party/blink/public/platform/web_string.h"
#include "third_party/blink/public/web/web_local_frame.h"
#include "url/gurl.h"

namespace extensions {

namespace {

bool IsFirefoxAddOnHost(const mojom::HostID& host_id) {
  if (host_id.type != mojom::HostID::HostType::kExtensions) {
    return false;
  }
  const Extension* extension =
      RendererExtensionRegistry::Get()->GetByID(host_id.id);
  return extension && IsFirefoxAddOn(*extension);
}

blink::WebStyleSheetKey StyleSheetKey(const GURL& url) {
  return blink::WebString::FromUtf8(url.spec());
}

}  // namespace

blink::WebStyleSheetKey FirefoxContentStyleSheetKey(
    const mojom::HostID& host_id,
    const GURL& url) {
  return IsFirefoxAddOnHost(host_id) ? StyleSheetKey(url)
                                     : blink::WebStyleSheetKey();
}

void ScriptInjectionManager::RunFirefoxScriptsInOpenPages(
    const mojom::HostID& host_id) {
  if (!IsFirefoxAddOnHost(host_id)) {
    return;
  }
  FirefoxContentScripts& state = firefox_content_scripts_[host_id.id];
  bool has_manifest_scripts = false;
  for (const std::unique_ptr<UserScript>& script :
       user_script_set_manager_->GetScriptsByHostID(host_id)->scripts_) {
    has_manifest_scripts |=
        script->GetSource() == UserScript::Source::kStaticContentScript;
    for (const std::unique_ptr<UserScript::Content>& css :
         script->css_scripts()) {
      state.style_sheets.insert(css->url());
    }
  }
  // Scripts that the add-on's background registers may arrive before the
  // manifest's.
  if (state.ran_in_open_pages || !has_manifest_scripts) {
    return;
  }
  state.ran_in_open_pages = true;

  // By token: a script may remove any frame.
  std::vector<blink::LocalFrameToken> tokens;
  for (const auto& [frame, status] : frame_statuses_) {
    tokens.push_back(frame->GetWebFrame()->GetLocalFrameToken());
  }
  for (const blink::LocalFrameToken& token : tokens) {
    for (mojom::RunLocation run_location :
         {mojom::RunLocation::kDocumentStart, mojom::RunLocation::kDocumentEnd,
          mojom::RunLocation::kDocumentIdle}) {
      blink::WebLocalFrame* web_frame =
          blink::WebLocalFrame::FromFrameToken(token);
      if (!web_frame) {
        break;
      }
      content::RenderFrame* frame =
          content::RenderFrame::FromWebFrame(web_frame);
      auto status = frame_statuses_.find(frame);
      if (status == frame_statuses_.end() || status->second < run_location) {
        break;
      }
      RunFirefoxInjections(
          frame, run_location,
          GetFirefoxManifestInjections(host_id, frame, run_location));
    }
  }
}

ScriptInjectionManager::ScriptInjectionVector
ScriptInjectionManager::GetFirefoxManifestInjections(
    const mojom::HostID& host_id,
    content::RenderFrame* frame,
    mojom::RunLocation run_location) {
  ScriptInjectionVector injections;
  UserScriptSet* scripts =
      user_script_set_manager_->GetScriptsByHostID(host_id);
  blink::WebLocalFrame* web_frame = frame->GetWebFrame();
  // No content script matches a view-source: page.
  if (!scripts || web_frame->IsViewSourceModeEnabled()) {
    return injections;
  }
  GURL document_url = ScriptContext::GetDocumentLoaderURLForFrame(web_frame);
  int tab_id = ExtensionFrameHelper::Get(frame)->tab_id();
  for (const std::unique_ptr<UserScript>& script : scripts->scripts_) {
    if (script->GetSource() != UserScript::Source::kStaticContentScript) {
      continue;
    }
    std::unique_ptr<ScriptInjection> injection = scripts->GetInjectionForScript(
        script.get(), frame, tab_id, run_location, document_url,
        /*is_declarative=*/false, activity_logging_enabled_);
    if (injection) {
      injections.push_back(std::move(injection));
    }
  }
  return injections;
}

void ScriptInjectionManager::RemoveFirefoxStyleSheets(
    const ExtensionId& extension_id) {
  auto scripts = firefox_content_scripts_.find(extension_id);
  if (scripts == firefox_content_scripts_.end()) {
    return;
  }
  for (const auto& [frame, status] : frame_statuses_) {
    blink::WebDocument document = frame->GetWebFrame()->GetDocument();
    for (const GURL& url : scripts->second.style_sheets) {
      document.RemoveInsertedStyleSheet(StyleSheetKey(url));
    }
  }
  firefox_content_scripts_.erase(scripts);
}

}  // namespace extensions
