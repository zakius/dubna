// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/firefox_early_responses.h"

#include <string>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/location.h"
#include "base/memory/weak_ptr.h"
#include "base/task/single_thread_task_runner.h"
#include "base/values.h"
#include "content/public/renderer/render_frame.h"
#include "content/public/renderer/render_frame_observer.h"
#include "content/public/renderer/render_frame_observer_tracker.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/manifest_handlers/background_info.h"
#include "extensions/common/mojom/extra_response_data.mojom.h"
#include "extensions/renderer/script_context.h"
#include "third_party/blink/public/platform/task_type.h"
#include "third_party/blink/public/web/web_document.h"
#include "third_party/blink/public/web/web_local_frame.h"
#include "url/gurl.h"

namespace extensions {

namespace {

// Lives from the creation of the background's script context to the page's
// DOMContentLoaded.
class EarlyResponses
    : public content::RenderFrameObserver,
      public content::RenderFrameObserverTracker<EarlyResponses> {
 public:
  explicit EarlyResponses(content::RenderFrame* frame)
      : content::RenderFrameObserver(frame),
        content::RenderFrameObserverTracker<EarlyResponses>(frame) {}
  EarlyResponses(const EarlyResponses&) = delete;
  EarlyResponses& operator=(const EarlyResponses&) = delete;

  base::WeakPtr<EarlyResponses> GetWeakPtr() {
    return weak_factory_.GetWeakPtr();
  }

  void Add(base::OnceClosure response) {
    responses_.push_back(std::move(response));
  }

 private:
  ~EarlyResponses() override = default;

  // content::RenderFrameObserver:
  void DidDispatchDOMContentLoadedEvent() override { ReleaseSoon(); }
  // For a script context that was created after DOMContentLoaded, and for a
  // page that was stopped before it.
  void DidFinishLoad() override { ReleaseSoon(); }
  void OnDestruct() override { delete this; }

  // In a task of its own, as answers come, since Blink is still finishing the
  // document.
  void ReleaseSoon() {
    render_frame()
        ->GetTaskRunner(blink::TaskType::kInternalDefault)
        ->PostTask(FROM_HERE, base::BindOnce(&EarlyResponses::Release,
                                             weak_factory_.GetWeakPtr()));
  }

  void Release() {
    std::vector<base::OnceClosure> responses = std::move(responses_);
    delete this;
    // One may close the page. The bindings then ignore the rest.
    for (base::OnceClosure& response : responses) {
      std::move(response).Run();
    }
  }

  std::vector<base::OnceClosure> responses_;
  base::WeakPtrFactory<EarlyResponses> weak_factory_{this};
};

void Respond(base::WeakPtr<EarlyResponses> early,
             mojom::LocalFrameHost::RequestCallback callback,
             bool success,
             base::ListValue response,
             const std::string& error,
             mojom::ExtraResponseDataPtr extra_data) {
  if (early) {
    early->Add(base::BindOnce(std::move(callback), success, std::move(response),
                              error, std::move(extra_data)));
    return;
  }
  std::move(callback).Run(success, std::move(response), error,
                          std::move(extra_data));
}

}  // namespace

void WatchFirefoxBackgroundLoad(const ScriptContext& context) {
  const Extension* extension = context.extension();
  content::RenderFrame* frame = context.GetRenderFrame();
  if (!extension || !frame || !IsFirefoxAddOn(*extension) ||
      !BackgroundInfo::HasGeneratedBackgroundPage(extension) ||
      context.url() != BackgroundInfo::GetBackgroundURL(extension) ||
      EarlyResponses::Get(frame)) {
    return;
  }
  // The document may still be the empty one before the page.
  blink::WebDocument document = frame->GetWebFrame()->GetDocument();
  if (GURL(document.Url()) == context.url() && document.IsLoaded()) {
    return;
  }
  new EarlyResponses(frame);  // Deletes itself.
}

mojom::LocalFrameHost::RequestCallback HoldEarlyFirefoxResponse(
    content::RenderFrame* frame,
    mojom::LocalFrameHost::RequestCallback callback) {
  EarlyResponses* early = EarlyResponses::Get(frame);
  return early ? base::BindOnce(&Respond, early->GetWeakPtr(),
                                std::move(callback))
               : std::move(callback);
}

}  // namespace extensions
