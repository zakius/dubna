// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include <memory>
#include <utility>

#include "base/functional/bind.h"
#include "base/memory/scoped_refptr.h"
#include "chrome/browser/extensions/chrome_extension_web_contents_observer.h"
#include "chrome/browser/extensions/extension_tab_util.h"
#include "content/public/common/child_process_id.h"
#include "content/public/browser/global_routing_id.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_process_host.h"
#include "content/public/browser/web_contents.h"
#include "extensions/browser/event_router.h"
#include "extensions/browser/extension_event_histogram_value.h"
#include "extensions/browser/script_injection_tracker.h"
#include "extensions/common/api/runtime.h"
#include "extensions/common/event_args.h"
#include "extensions/common/mojom/firefox_running_script.mojom.h"

namespace extensions {

// Firefox add-ons (dubna): runtime.onPerformanceWarning. As in Firefox, a
// content script gets it when it keeps the page busy while the user's input
// waits. Chromium's hang monitor notices that by itself, so nothing is measured
// here, and the renderer is asked only when an add-on listens.
void ChromeExtensionWebContentsObserver::OnRendererUnresponsive(
    content::RenderProcessHost* process) {
  const EventRouter* const router =
      EventRouter::Get(web_contents()->GetBrowserContext());
  if (!router || !router->HasEventListener(
                     api::runtime::OnPerformanceWarning::kEventName)) {
    return;
  }
  // An earlier question that has no answer yet is dropped.
  firefox_running_script_.reset();
  process->BindReceiver(firefox_running_script_.BindNewPipeAndPassReceiver());
  // Unretained: `this` owns the remote.
  firefox_running_script_->GetContentScript(base::BindOnce(
      &ChromeExtensionWebContentsObserver::SendFirefoxPerformanceWarning,
      base::Unretained(this), process->GetID()));
}

void ChromeExtensionWebContentsObserver::SendFirefoxPerformanceWarning(
    content::ChildProcessId process_id,
    mojom::FirefoxContentScriptPtr script) {
  firefox_running_script_.reset();
  if (!script) {
    return;
  }
  // The script's frame can be in another tab of the same process.
  content::RenderFrameHost* const frame =
      content::RenderFrameHost::FromFrameToken(
          content::GlobalRenderFrameHostToken(process_id, script->frame_token));
  // The answer comes from the page's process, which could name any add-on.
  if (!frame ||
      !ScriptInjectionTracker::DidProcessRunContentScriptFromExtension(
          *frame->GetProcess(), script->extension_id)) {
    return;
  }

  api::runtime::OnPerformanceWarning::Details details;
  details.category = api::runtime::OnPerformanceWarningCategory::kContentScript;
  details.severity = api::runtime::OnPerformanceWarningSeverity::kHigh;
  // Firefox's text.
  details.description =
      "Slow extension content script caused a page hang, user was warned.";
  const int tab_id = ExtensionTabUtil::GetTabId(
      content::WebContents::FromRenderFrameHost(frame)
          ->GetOutermostWebContents());
  if (tab_id != -1) {
    details.tab_id = tab_id;
  }

  content::BrowserContext* const context = frame->GetBrowserContext();
  EventRouter::Get(context)->DispatchEventToExtension(
      script->extension_id,
      std::make_unique<Event>(
          events::FOR_TEST, api::runtime::OnPerformanceWarning::kEventName,
          base::MakeRefCounted<EventArgs>(
              api::runtime::OnPerformanceWarning::Create(details)),
          context));
}

}  // namespace extensions
