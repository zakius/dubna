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
#include "extensions/renderer/script_injector.h"
#include "extensions/renderer/user_script_set.h"
#include "extensions/renderer/user_script_set_manager.h"
#include "third_party/blink/public/common/tokens/tokens.h"
#include "third_party/blink/public/web/web_document.h"
#include "third_party/blink/public/web/web_local_frame.h"

namespace extensions {

namespace {

// Whether a click on the button of `host_id` runs its content scripts.
bool RunsScriptsOnClick(const mojom::HostID& host_id) {
  if (host_id.type != mojom::HostID::HostType::kExtensions) {
    return false;
  }
  const Extension* extension =
      RendererExtensionRegistry::Get()->GetByID(host_id.id);
  return extension && IsFirefoxAddOn(*extension) &&
         extension->manifest_version() >= 3;
}

}  // namespace

std::string ScriptInjector::ContentScriptId() const {
  return std::string();
}

FirefoxActiveScripts::Scripts::Scripts() = default;
FirefoxActiveScripts::Scripts::Scripts(Scripts&&) = default;
FirefoxActiveScripts::Scripts& FirefoxActiveScripts::Scripts::operator=(
    Scripts&&) = default;
FirefoxActiveScripts::Scripts::~Scripts() = default;

FirefoxActiveScripts::FirefoxActiveScripts() = default;
FirefoxActiveScripts::~FirefoxActiveScripts() = default;

void FirefoxActiveScripts::Activate(const blink::DocumentToken& document,
                                    const ExtensionId& extension_id) {
  SetDocument(document);
  scripts_[extension_id].clicked = true;
}

bool FirefoxActiveScripts::IsActive(const blink::DocumentToken& document,
                                    const ExtensionId& extension_id) const {
  auto scripts = scripts_.find(extension_id);
  return document_ == document && scripts != scripts_.end() &&
         scripts->second.clicked;
}

bool FirefoxActiveScripts::AddScript(const blink::DocumentToken& document,
                                     const ExtensionId& extension_id,
                                     const std::string& script_id,
                                     mojom::RunLocation run_location) {
  SetDocument(document);
  return scripts_[extension_id].ran.emplace(script_id, run_location).second;
}

void FirefoxActiveScripts::Forget(const ExtensionId& extension_id) {
  scripts_.erase(extension_id);
}

void FirefoxActiveScripts::SetDocument(const blink::DocumentToken& document) {
  if (document_ != document) {
    document_ = document;
    scripts_.clear();
  }
}

bool WaitsForFirefoxClick(const mojom::HostID& host_id,
                          content::RenderFrame& frame) {
  return RunsScriptsOnClick(host_id) &&
         !ExtensionFrameHelper::Get(&frame)->firefox_active_scripts().IsActive(
             frame.GetWebFrame()->GetDocument().Token(), host_id.id);
}

bool MayRunFirefoxScriptAgain(const mojom::HostID& host_id,
                              const std::string& script_id,
                              mojom::RunLocation run_location,
                              content::RenderFrame& frame) {
  return script_id.empty() || !RunsScriptsOnClick(host_id) ||
         ExtensionFrameHelper::Get(&frame)->firefox_active_scripts().AddScript(
             frame.GetWebFrame()->GetDocument().Token(), host_id.id, script_id,
             run_location);
}

void ScriptInjectionManager::ForgetFirefoxScripts(
    const ExtensionId& extension_id) {
  for (const auto& [frame, status] : frame_statuses_) {
    ExtensionFrameHelper::Get(frame)->firefox_active_scripts().Forget(
        extension_id);
  }
}

void ScriptInjectionManager::RunFirefoxScripts(
    content::RenderFrame* frame,
    const ExtensionId& extension_id) {
  ExtensionFrameHelper::Get(frame)->firefox_active_scripts().Activate(
      frame->GetWebFrame()->GetDocument().Token(), extension_id);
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
