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
// forgets the old world. As in Firefox, whenever an add-on stops, everything
// that its old scripts do ends (timers, listeners, observers, promises), as if
// the page had gone, and its style sheets go, those of its insertCSS() calls
// too. Otherwise a page would have the old version at work beside the new one.
// What the scripts added to the page stays.

#include "extensions/renderer/firefox_open_pages.h"

#include <memory>
#include <utility>
#include <vector>

#include "content/public/renderer/render_frame.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/mojom/code_injection.mojom.h"
#include "extensions/common/mojom/context_type.mojom.h"
#include "extensions/common/mojom/css_origin.mojom-shared.h"
#include "extensions/common/mojom/frame.mojom.h"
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
#include "third_party/blink/public/web/web_css_origin.h"
#include "third_party/blink/public/web/web_firefox_page_objects.h"
#include "third_party/blink/public/web/web_local_frame.h"
#include "url/gurl.h"
#include "v8/include/v8-local-handle.h"

namespace extensions {

namespace {

blink::WebStyleSheetKey StyleSheetKey(const GURL& url) {
  return blink::WebString::FromUtf8(url.spec());
}

}  // namespace

bool IsFirefoxAddOnHost(const mojom::HostID& host_id) {
  if (host_id.type != mojom::HostID::HostType::kExtensions) {
    return false;
  }
  const Extension* extension =
      RendererExtensionRegistry::Get()->GetByID(host_id.id);
  return extension && IsFirefoxAddOn(*extension);
}

blink::WebStyleSheetKey FirefoxContentStyleSheetKey(
    const mojom::HostID& host_id,
    const GURL& url) {
  return IsFirefoxAddOnHost(host_id) ? StyleSheetKey(url)
                                     : blink::WebStyleSheetKey();
}

void EndFirefoxContentScripts(ScriptContext* context) {
  if (!context->extension() || !IsFirefoxAddOn(*context->extension()) ||
      (context->context_type() != mojom::ContextType::kContentScript &&
       context->context_type() != mojom::ContextType::kUserScript)) {
    return;
  }
  v8::HandleScope scope(context->isolate());
  blink::EndFirefoxWorld(context->v8_context());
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

void ScriptInjectionManager::CountFirefoxInsertedCss(
    const mojom::ExecuteCodeParams& params) {
  if (!params.injection->is_css() || !IsFirefoxAddOnHost(*params.host_id)) {
    return;
  }
  const mojom::CSSInjection& css = *params.injection->get_css();
  if (css.operation != mojom::CSSInjection::Operation::kAdd) {
    return;
  }
  for (const mojom::CSSSourcePtr& source : css.sources) {
    if (source->key) {
      ++firefox_content_scripts_[params.host_id->id]
            .inserted_css[{css.css_origin, *source->key}];
    }
  }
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
    // Each call removes one copy, and a document has at most `count`.
    for (const auto& [css, count] : scripts->second.inserted_css) {
      for (int i = 0; i < count; ++i) {
        document.RemoveInsertedStyleSheet(
            blink::WebString::FromUtf8(css.second),
            css.first == mojom::CSSOrigin::kUser
                ? blink::WebCssOrigin::kUser
                : blink::WebCssOrigin::kAuthor);
      }
    }
  }
  firefox_content_scripts_.erase(scripts);
}

}  // namespace extensions
