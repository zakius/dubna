// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "third_party/blink/renderer/core/page/firefox_menu_override.h"

#include <optional>
#include <string>
#include <utility>

#include "base/memory/scoped_refptr.h"
#include "base/no_destructor.h"
#include "third_party/blink/public/common/context_menu_data/context_menu_data.h"
#include "third_party/blink/public/web/web_firefox_menu_override.h"
#include "third_party/blink/renderer/core/execution_context/security_context.h"
#include "third_party/blink/renderer/core/frame/local_frame.h"
#include "third_party/blink/renderer/core/frame/web_local_frame_impl.h"
#include "third_party/blink/renderer/platform/weborigin/security_origin.h"

namespace blink {

namespace {

struct PendingOverride {
  scoped_refptr<const SecurityOrigin> origin;
  mojom::FirefoxMenuOverrideKind kind;
  std::string id;
};

std::optional<PendingOverride>& GetPendingOverride() {
  static base::NoDestructor<std::optional<PendingOverride>> pending;
  return *pending;
}

}  // namespace

void SetFirefoxMenuOverride(WebLocalFrame& web_frame,
                            mojom::FirefoxMenuOverrideKind kind,
                            const std::string& id) {
  const LocalFrame* frame = To<WebLocalFrameImpl>(web_frame).GetFrame();
  if (!frame) {
    return;
  }
  GetPendingOverride() = PendingOverride{
      frame->GetSecurityContext()->GetSecurityOrigin(), kind, id};
}

void ClearFirefoxMenuOverride() {
  GetPendingOverride().reset();
}

void TakeFirefoxMenuOverride(const LocalFrame& frame, ContextMenuData& data) {
  std::optional<PendingOverride> pending =
      std::exchange(GetPendingOverride(), std::nullopt);
  if (pending && pending->origin->IsSameOriginWith(
                     frame.GetSecurityContext()->GetSecurityOrigin())) {
    data.firefox_menu_override = pending->kind;
    data.firefox_menu_override_id = std::move(pending->id);
  }
}

}  // namespace blink
