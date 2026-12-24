// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

// Firefox add-ons (dubna's webextensions/README.md): Firefox runs a
// document_idle script (content_scripts, contentScripts.register(),
// scripting, tabs.executeScript()) when the page goes idle after
// DOMContentLoaded, or after the load event if that comes first
// (ExtensionContent.sys.mjs' injectInto()). A page that loads quickly sees
// its script with readyState "complete"; a page that waits for a slow frame
// or image sees it "interactive". Chromium runs document_idle scripts 200 ms
// after DOMContentLoaded, or just before the load event if that comes first,
// where readyState is still "interactive" (Document::CheckCompletedInternal()).
//
// So a Firefox add-on's document_idle injections that would run at that
// point just before the load event wait with the pending injections, and
// run after the frame's load event, or at the 200 ms timer if that comes
// first: the timer stands for Firefox's idle, and runs them on a page stopped
// before its load event, which never dispatches one. Other extensions keep
// Chromium's timing.
//
// A child frame whose page is slow to come holds an empty document meanwhile.
// Firefox takes that as loaded, and scripting.executeScript() runs there.
// Chromium waits, since that document never reaches DOMContentLoaded.

#include "content/public/renderer/render_frame.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/mojom/host_id.mojom.h"
#include "extensions/common/mojom/run_location.mojom-shared.h"
#include "extensions/renderer/renderer_extension_registry.h"
#include "extensions/renderer/script_injection.h"
#include "extensions/renderer/script_injection_manager.h"
#include "extensions/renderer/scripts_run_info.h"
#include "third_party/blink/public/web/web_document_loader.h"
#include "third_party/blink/public/web/web_local_frame.h"

namespace extensions {

namespace {

bool IsFirefoxAddOnInjection(const ScriptInjection& injection) {
  if (injection.host_id().type != mojom::HostID::HostType::kExtensions) {
    return false;
  }
  const Extension* extension =
      RendererExtensionRegistry::Get()->GetByID(injection.host_id().id);
  return extension && IsFirefoxAddOn(*extension);
}

}  // namespace

bool ScriptInjectionManager::SetFirefoxIdleBeforeLoad(bool before_load) {
  bool was_before_load = firefox_idle_before_load_;
  firefox_idle_before_load_ = before_load;
  return was_before_load;
}

// static
bool ScriptInjectionManager::IsFirefoxFrameWithoutPage(
    content::RenderFrame& frame,
    const ScriptInjection& injection) {
  blink::WebLocalFrame* web_frame = frame.GetWebFrame();
  return !web_frame->IsOutermostMainFrame() &&
         !web_frame->GetDocumentLoader()->HasLoadedNonInitialEmptyDocument() &&
         IsFirefoxAddOnInjection(injection);
}

bool ScriptInjectionManager::WaitsForFirefoxLoadEvent(
    mojom::RunLocation run_location,
    const ScriptInjection& injection) const {
  return firefox_idle_before_load_ &&
         run_location == mojom::RunLocation::kDocumentIdle &&
         IsFirefoxAddOnInjection(injection);
}

void ScriptInjectionManager::InjectFirefoxIdleScripts(
    content::RenderFrame* frame) {
  auto status = frame_statuses_.find(frame);
  if (status == frame_statuses_.end() ||
      status->second != mojom::RunLocation::kDocumentIdle) {
    return;
  }
  // The Firefox add-ons' pending injections in `frame`. Those that wait for
  // permission go back to the pending ones, as TryToInject() finds.
  ScriptInjectionVector waiting;
  for (auto iter = pending_injections_.begin();
       iter != pending_injections_.end();) {
    if ((*iter)->render_frame() == frame && IsFirefoxAddOnInjection(**iter)) {
      waiting.push_back(std::move(*iter));
      iter = pending_injections_.erase(iter);
    } else {
      ++iter;
    }
  }
  RunFirefoxInjections(frame, mojom::RunLocation::kDocumentIdle,
                       std::move(waiting));
}

void ScriptInjectionManager::RunFirefoxInjections(
    content::RenderFrame* frame,
    mojom::RunLocation run_location,
    ScriptInjectionVector injections) {
  if (injections.empty()) {
    return;
  }
  // As InjectScripts(): a script may remove its own frame, which ends the
  // run.
  active_injection_frames_.insert(frame);
  ScriptsRunInfo scripts_run_info(frame, run_location);
  for (std::unique_ptr<ScriptInjection>& injection : injections) {
    if (!active_injection_frames_.contains(frame)) {
      break;
    }
    TryToInject(std::move(injection), run_location, &scripts_run_info);
  }
  active_injection_frames_.erase(frame);
  scripts_run_info.LogRun(activity_logging_enabled_);
}

}  // namespace extensions
