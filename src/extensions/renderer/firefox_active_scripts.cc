// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

// Firefox add-ons (dubna's webextensions/README.md): the renderer's part of
// chrome/browser/extensions/firefox_active_scripts.cc.

#include "extensions/renderer/firefox_active_scripts.h"

#include "content/public/renderer/render_frame.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/mojom/host_id.mojom.h"
#include "extensions/common/mojom/run_location.mojom-shared.h"
#include "extensions/renderer/extension_frame_helper.h"
#include "extensions/renderer/renderer_extension_registry.h"
#include "extensions/renderer/script_injection.h"
#include "extensions/renderer/script_injection_manager.h"
#include "extensions/renderer/user_script_set.h"
#include "extensions/renderer/user_script_set_manager.h"
#include "third_party/blink/public/common/tokens/tokens.h"
#include "third_party/blink/public/web/web_document.h"
#include "third_party/blink/public/web/web_local_frame.h"

namespace extensions {

FirefoxActiveScripts::FirefoxActiveScripts() = default;
FirefoxActiveScripts::~FirefoxActiveScripts() = default;

bool FirefoxActiveScripts::Activate(const blink::DocumentToken& document,
                                    const ExtensionId& extension_id) {
  if (document_ != document) {
    document_ = document;
    extensions_.clear();
  }
  return extensions_.insert(extension_id).second;
}

bool FirefoxActiveScripts::IsActive(const blink::DocumentToken& document,
                                    const ExtensionId& extension_id) const {
  return document_ == document && extensions_.contains(extension_id);
}

bool WaitsForFirefoxClick(const mojom::HostID& host_id,
                          content::RenderFrame& frame) {
  if (host_id.type != mojom::HostID::HostType::kExtensions) {
    return false;
  }
  const Extension* extension =
      RendererExtensionRegistry::Get()->GetByID(host_id.id);
  return extension && IsFirefoxAddOn(*extension) &&
         extension->manifest_version() >= 3 &&
         !ExtensionFrameHelper::Get(&frame)->firefox_active_scripts().IsActive(
             frame.GetWebFrame()->GetDocument().Token(), host_id.id);
}

void ScriptInjectionManager::RunFirefoxScripts(
    content::RenderFrame* frame,
    const ExtensionId& extension_id) {
  if (!ExtensionFrameHelper::Get(frame)->firefox_active_scripts().Activate(
          frame->GetWebFrame()->GetDocument().Token(), extension_id)) {
    return;
  }
  // By token: a script may remove the frame.
  const blink::LocalFrameToken token =
      frame->GetWebFrame()->GetLocalFrameToken();
  // The points that the page hasn't reached run their scripts themselves.
  for (mojom::RunLocation run_location :
       {mojom::RunLocation::kDocumentStart, mojom::RunLocation::kDocumentEnd,
        mojom::RunLocation::kDocumentIdle}) {
    if (!blink::WebLocalFrame::FromFrameToken(token)) {
      return;
    }
    auto status = frame_statuses_.find(frame);
    UserScriptSet* scripts = user_script_set_manager_->GetScriptsByHostID(
        mojom::HostID(mojom::HostID::HostType::kExtensions, extension_id));
    if (!scripts || status == frame_statuses_.end() ||
        status->second < run_location) {
      return;
    }
    ScriptInjectionVector injections;
    scripts->GetInjections(&injections, frame,
                           ExtensionFrameHelper::Get(frame)->tab_id(),
                           run_location, activity_logging_enabled_);
    RunFirefoxInjections(frame, run_location, std::move(injections));
  }
}

}  // namespace extensions
