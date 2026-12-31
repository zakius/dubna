// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/firefox_top_level_about_blank.h"

#include "content/public/renderer/render_frame.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/firefox_host_permissions.h"
#include "extensions/common/mojom/host_id.mojom.h"
#include "extensions/common/permissions/permission_set.h"
#include "extensions/common/permissions/permissions_data.h"
#include "extensions/common/user_script.h"
#include "extensions/renderer/extension_frame_helper.h"
#include "extensions/renderer/renderer_extension_registry.h"
#include "third_party/blink/public/platform/web_security_origin.h"
#include "third_party/blink/public/web/web_document.h"
#include "third_party/blink/public/web/web_document_loader.h"
#include "third_party/blink/public/web/web_local_frame.h"
#include "url/gurl.h"
#include "url/origin.h"
#include "url/url_constants.h"

namespace extensions {

namespace {

// Whether `frame` holds a top-level about:blank that no other document made.
// For one that a page opened, Chromium's check reaches the maker's origin (a
// sandboxed page's popup) and decides by it.
bool IsTopLevelAboutBlankWithoutMaker(blink::WebLocalFrame* frame) {
  if (!frame->IsOutermostMainFrame() ||
      GURL(frame->GetDocument().Url()) != GURL(url::kAboutBlankURL)) {
    return false;
  }
  url::Origin origin = frame->GetSecurityOrigin();
  return origin.opaque() &&
         !origin.GetTupleOrPrecursorTupleIfOpaque().IsValid();
}

}  // namespace

bool MayScriptFirefoxTopLevelAboutBlank(
    const ExtensionId& extension_id,
    blink::WebLocalFrame* frame,
    mojom::MatchOriginAsFallbackBehavior match_origin_as_fallback) {
  if (match_origin_as_fallback ==
          mojom::MatchOriginAsFallbackBehavior::kNever ||
      !IsTopLevelAboutBlankWithoutMaker(frame)) {
    return false;
  }
  const Extension* extension =
      RendererExtensionRegistry::Get()->GetByID(extension_id);
  if (!extension || !IsFirefoxAddOn(*extension)) {
    return false;
  }
  const PermissionsData& permissions = *extension->permissions_data();
  const int tab_id =
      ExtensionFrameHelper::Get(content::RenderFrame::FromWebFrame(frame))
          ->tab_id();
  return permissions.HasActiveTab(tab_id) ||
         MatchesAllWebUrls(permissions.active_permissions().explicit_hosts());
}

bool MayRunFirefoxContentScriptInTopLevelAboutBlank(
    const UserScript& script,
    blink::WebLocalFrame* frame) {
  // The browser doesn't track scripts in a tab's initial empty document
  // (ScriptInjectionTracker), so none may run there.
  if (script.host_id().type != mojom::HostID::HostType::kExtensions ||
      script.match_origin_as_fallback() ==
          mojom::MatchOriginAsFallbackBehavior::kNever ||
      !IsTopLevelAboutBlankWithoutMaker(frame) ||
      !frame->GetDocumentLoader()->HasLoadedNonInitialEmptyDocument()) {
    return false;
  }
  const Extension* extension =
      RendererExtensionRegistry::Get()->GetByID(script.extension_id());
  // As in Firefox, a script with include_globs isn't for every page, whatever
  // its patterns are.
  if (!extension || !IsFirefoxAddOn(*extension) ||
      !MatchesAllWebUrls(script.url_patterns()) || !script.globs().empty()) {
    return false;
  }
  const PermissionSet& permissions =
      extension->permissions_data()->active_permissions();
  return MatchesAllWebUrls(script.GetSource() ==
                                   UserScript::Source::kStaticContentScript
                               ? permissions.scriptable_hosts()
                               : permissions.explicit_hosts());
}

mojom::RunLocation FirefoxRunLocation(const UserScript& script,
                                      blink::WebLocalFrame* frame) {
  if (!MayRunFirefoxContentScriptInTopLevelAboutBlank(script, frame)) {
    return script.run_location();
  }
  return script.run_location() == mojom::RunLocation::kDocumentStart
             ? mojom::RunLocation::kDocumentEnd
             : mojom::RunLocation::kDocumentIdle;
}

}  // namespace extensions
